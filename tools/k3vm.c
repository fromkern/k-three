/*
 * k3vm - command-line loader and runner for K-Three ISA v1 programs.
 *
 * Input format is the k3asm/k3dis word-image format: whitespace-separated
 * signed decimal words, with ';', '#' and '//' comments.
 *
 * Exit status:
 *   0  program halted normally
 *   2  program trapped
 *   3  step limit reached
 *   1  usage, input or load error
 *   128 + signal  interrupted terminal session
 */

#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <sys/socket.h>
#include <unistd.h>

#include "disasm.h"
#include "image.h"
#include "io.h"
#include "syscall.h"
#include "ternary.h"
#include "vm.h"
#include "control.h"

static const char *status_name(k3_vm_status status)
{
    switch (status) {
    case K3_VM_RUNNING:
        return "running";
    case K3_VM_HALTED:
        return "halted";
    case K3_VM_TRAPPED:
        return "trapped";
    default:
        return "unknown";
    }
}

static const char *reason_name(k3_trap_reason reason)
{
    switch (reason) {
    case K3_TRAP_NONE:
        return "none";
    case K3_TRAP_ILLEGAL:
        return "illegal";
    case K3_TRAP_OVERFLOW:
        return "overflow";
    case K3_TRAP_SHIFT:
        return "shift";
    case K3_TRAP_MEMORY:
        return "memory";
    case K3_TRAP_EXPLICIT:
        return "explicit";
    case K3_TRAP_INTERRUPT:
        return "interrupt";
    default:
        return "unknown";
    }
}

static void dump_registers(const k3_vm *vm)
{
    for (unsigned i = 0; i < K3_VM_REGISTER_COUNT; ++i) {
        bt_word word;
        int64_t value = 0;

        (void)k3_vm_get_reg(vm, (uint8_t)i, &word);
        (void)bt_word_to_i64(&word, &value);
        printf("r%u = %lld\n", i, (long long)value);
    }
}

static void dump_memory(const k3_vm *vm)
{
    uint64_t cursor = 0; k3_addr base;
    while (k3_memory_next_mapping(&vm->memory, vm->asid, &cursor, &base)) {
        for (k3_addr i = 0; i < K3_PAGE_WORDS; ++i) {
            bt_word word;
            if (!k3_vm_get_mem(vm, base + i, &word)) continue;
            int64_t value = bt_word_value(&word);
            if (value) printf("mem[%llu] = %lld\n", (unsigned long long)(base + i), (long long)value);
        }
    }
}

/* Optional sparse trace for long supervisor runs. Store pc + 1 so that
 * address zero and the last T27 address are both observable. */
#define TRACE_SLOTS 1024
static k3_addr trace_pcs[TRACE_SLOTS];

static bool match_pc(k3_addr pc, bool insert)
{
    size_t i = (size_t)(pc % TRACE_SLOTS);
    for (size_t n = 0; n < TRACE_SLOTS; ++n) {
        if (trace_pcs[i] == pc + 1) return true;
        if (!trace_pcs[i]) {
            if (insert) trace_pcs[i] = pc + 1;
            return insert;
        }
        i = (i + 1) % TRACE_SLOTS;
    }
    return false;
}

static void trace_selected_pc(void *user, const k3_vm *vm)
{
    (void)user;
    /* The fetch can be redirected by an IRQ after the pre-step PC check.
     * on_step sees the actual fetched PC and the post-instruction context. */
    k3_addr pc = k3_vm_last_pc(vm);
    if (match_pc(pc, false)) {
        fprintf(stderr, "fetched=%llu pc=%llu next=%llu after_asid=%u after_mode=%s",
                (unsigned long long)k3_vm_instruction_count(vm), (unsigned long long)pc,
                (unsigned long long)k3_vm_pc(vm), vm->asid,
                vm->mode == K3_MODE_USER ? "user" : "kernel");
        if (vm->trap_context_valid) {
            fprintf(stderr, " reason=%s code=%d saved_pc=%llu",
                    reason_name(vm->trap_reason), (int)vm->trap_code,
                    (unsigned long long)vm->saved_pc);
            if (vm->trap_reason == K3_TRAP_MEMORY)
                fprintf(stderr, " fault_address=%llu access=%u cause=%d",
                        (unsigned long long)vm->fault.address, vm->fault.access,
                        (int)vm->fault.cause);
        }
        fputc('\n', stderr);
    }
}

static void trace_instruction(const k3_vm *vm)
{
    k3_addr pc = k3_vm_pc(vm);
    char text[160];

    if (pc > K3_VM_MAX_ADDRESS) {
        fprintf(stderr, "pc=%04llu  <fetch fault> ; asid=%u mode=%s\n",
                (unsigned long long)pc, vm->asid, vm->mode == K3_MODE_USER ? "user" : "kernel");
        return;
    }

    size_t available = 1;

    if ((size_t)pc + 1 < K3_VM_MEMORY_WORDS) {
        available = 2;
    }
    bt_word words[2];
    if (!k3_vm_get_mem(vm, pc, &words[0])) {
        fprintf(stderr, "pc=%04llu  <fetch fault> ; asid=%u mode=%s\n",
                (unsigned long long)pc, vm->asid, vm->mode == K3_MODE_USER ? "user" : "kernel");
        return;
    }
    available = pc < K3_ADDRESS_MAX && k3_vm_get_mem(vm, pc + 1, &words[1]) ? 2 : 1;
    (void)k3_disasm_format(words, available, 0, text, sizeof(text));
    fprintf(stderr, "pc=%04llu  %s ; asid=%u mode=%s\n", (unsigned long long)pc, text,
            vm->asid, vm->mode == K3_MODE_USER ? "user" : "kernel");
}

/* The peer transports exactly one Ethernet frame per datagram. It is
 * selected explicitly by the caller, never discovered on a host network. */
static bool net_send(void *user, const uint8_t *data, size_t count)
{
    return send(*(int *)user, data, count, MSG_DONTWAIT | MSG_NOSIGNAL) == (ssize_t)count;
}

static int net_receive(void *user, uint8_t *data, size_t capacity)
{
    ssize_t n = recv(*(int *)user, data, capacity, MSG_DONTWAIT | MSG_TRUNC);
    if (n < 0)
        return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 0 : -1;
    return n > 0 && n <= (ssize_t)capacity ? (int)n : -1;
}

static bool unix_socket(int fd, int kind)
{
    struct sockaddr_storage peer;
    int type;
    socklen_t n = sizeof(type), length = sizeof(peer);
    return getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &n) == 0 &&
           type == kind && getpeername(fd, (struct sockaddr *)&peer, &length) == 0 &&
           peer.ss_family == AF_UNIX;
}

/* A single connected local packet channel. Permanently retire it after
 * a transport failure so a late reply cannot satisfy another request. */
static int crypto_request(void *user, uint8_t *buf, size_t n, size_t capacity)
{
    int *fd = user;
    struct pollfd p = { .fd = *fd, .events = POLLIN };
    if (*fd >= 0 && send(*fd, buf, n, MSG_DONTWAIT | MSG_NOSIGNAL) == (ssize_t)n &&
        poll(&p, 1, 5000) > 0 && (p.revents & POLLIN)) {
        ssize_t got = recv(*fd, buf, capacity, MSG_DONTWAIT | MSG_TRUNC);
        if (got > 0 && got <= (ssize_t)capacity) return (int)got;
    }
    *fd = -1;
    return -1;
}

static volatile sig_atomic_t terminal_signal;

static void interrupt_terminal(int signum)
{
    terminal_signal = signum;
}

/* Leave output processing alone. Pass input including CR, ^C, ^D and
 * erase to the guest. Reserve ^] for ending a foreground VM session. */
static bool start_terminal(struct termios *saved)
{
    const int signals[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGPIPE };
    struct sigaction action = { .sa_handler = interrupt_terminal };
    if (tcgetattr(STDIN_FILENO, saved) || sigemptyset(&action.sa_mask))
        return false;
    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i)
        if (sigaction(signals[i], &action, NULL))
            return false;

    struct termios tty = *saved;
    tty.c_iflag &= (tcflag_t)~(ICRNL | INLCR | IGNCR | ISTRIP | IXON | PARMRK);
    tty.c_lflag &= (tcflag_t)~(ICANON | ECHO | ECHONL | IEXTEN);
    tty.c_lflag |= ISIG;
    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 0;
    tty.c_cc[VINTR] = 29;
    tty.c_cc[VQUIT] = tty.c_cc[VSUSP] = _POSIX_VDISABLE;
    return tcsetattr(STDIN_FILENO, TCSANOW, &tty) == 0;
}

static k3_vm_status run_program(k3_vm *vm, uint64_t max_steps, bool trace, bool terminal,
                                uint64_t *executed)
{
    uint64_t before = k3_vm_instruction_count(vm);
    uint64_t steps = 0;

    if (max_steps == 0) {
        max_steps = UINT64_MAX; /* 0 means infinite / run until halt or exit */
    }

    if (!trace) {
        if (terminal) return k3_vm_run_terminal(vm, max_steps, executed, &terminal_signal);
        return k3_vm_run(vm, max_steps, executed);
    }

    while (!terminal_signal && steps < max_steps && k3_vm_get_status(vm) == K3_VM_RUNNING) {
        trace_instruction(vm);
        (void)k3_vm_step(vm);
        ++steps;
    }

    if (executed != NULL) {
        *executed = k3_vm_instruction_count(vm) - before;
    }
    return k3_vm_get_status(vm);
}

static bool send_frame(void *user, const uint8_t *pixels, size_t count)
{
    int fd = *(int *)user;
    while (count && !terminal_signal) {
        ssize_t n = write(fd, pixels, count);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        pixels += n;
        count -= (size_t)n;
    }
    return count == 0;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "usage: %s [-t | --trace-pc ADDRESS ...] [-d] [-m] [-q] [--no-io | --no-syscalls | --uart-terminal] [--control] [--framebuffer-fd N] [--framebuffer-wide] [--stack ADDRESS] [--disk PATH] [--net-fd N] [--crypto-fd N] [--memory-limit BYTES] [-s max_steps] program.k3\n"
            "  -t, --trace      print each executed instruction to stderr\n"
            "      --trace-pc N report fetches at address N (repeat for up to 1024 addresses)\n"
            "  -d, --dump       print registers after the program stops\n"
            "  -m, --memory     print non-zero memory after the program stops\n"
            "  -q, --quiet      do not print the status line\n"
            "      --no-io      disable host syscalls and standard peripherals\n"
            "      --no-syscalls disable host syscalls and keep MMIO devices\n"
            "      --uart-terminal use unbuffered terminal input, no host syscalls (Ctrl-] stops VM)\n"
            "      --framebuffer-wide select 486x324 instead of 324x216 at reset\n"
            "      --framebuffer-fd N send indexed frames to an inherited descriptor (N >= 3)\n"
            "      --crypto-fd N attach a trusted primitive accelerator (Unix seqpacket)\n"
            "      --net-fd N   connect K3NIC to a connected Unix datagram socket (N >= 3)\n"
            "      --disk PATH  create or open a persistent T27 disk image\n"
            "      --control    enable supervisor MMU/trap control device\n"
            "  -s, --steps N    step limit (default 1000000)\n",
            prog);
}

int main(int argc, char **argv)
{
    bool trace = false;
    bool sparse_trace = false;
    bool dump_regs = false;
    bool dump_mem = false;
    bool quiet = false;
    bool enable_io = true;
    bool enable_syscalls = true;
    bool terminal = false;
    bool enable_control = false;
    int frame_fd = -1, net_fd = -1, crypto_fd = -1;
    bool wide_frame = false;
    unsigned long long max_steps = 1000000;
    const char *path = NULL, *disk_path = NULL;
    static bt_word default_image[K3_IMAGE_MAX_WORDS];
    size_t count = 0;
    k3_vm vm;
    uint64_t executed = 0;
    k3_addr stack_address = 0;
    size_t memory_limit = K3_MEMORY_DEFAULT_LIMIT;
    k3_vm_status status;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--trace") == 0) {
            trace = true;
        } else if (strcmp(argv[i], "--trace-pc") == 0 && i + 1 < argc) {
            char *end;
            const char *arg = argv[++i];
            unsigned long long pc = strtoull(arg, &end, 10);
            if (*arg < '0' || *arg > '9' || *end || pc > K3_ADDRESS_MAX ||
                !match_pc(pc, true)) {
                fprintf(stderr, "%s: invalid or excessive trace address '%s'\n", argv[0], arg);
                return 1;
            }
            sparse_trace = true;
        } else if (strcmp(argv[i], "-d") == 0 ||
                   strcmp(argv[i], "--dump") == 0) {
            dump_regs = true;
        } else if (strcmp(argv[i], "-m") == 0 ||
                   strcmp(argv[i], "--memory") == 0) {
            dump_mem = true;
        } else if (strcmp(argv[i], "-q") == 0 ||
                   strcmp(argv[i], "--quiet") == 0) {
            quiet = true;
        } else if (strcmp(argv[i], "--disk") == 0 && i + 1 < argc && !disk_path) {
            disk_path = argv[++i];
        } else if (strcmp(argv[i], "--memory-limit") == 0 && i + 1 < argc) {
            char *end; const char *arg = argv[++i];
            unsigned long long value = strtoull(arg, &end, 10);
            if (*arg == '-' || end == arg || *end || value > SIZE_MAX) return 1;
            memory_limit = (size_t)value;
        } else if (strcmp(argv[i], "--stack") == 0 && i + 1 < argc) {
            char *end; const char *arg = argv[++i];
            stack_address = strtoull(arg, &end, 10);
            if (*arg == '-' || end == arg || *end || stack_address > K3_ADDRESS_MAX || !stack_address) return 1;
        } else if (strcmp(argv[i], "--crypto-fd") == 0 && i + 1 < argc) {
            char *end;
            const char *arg = argv[++i];
            long fd = strtol(arg, &end, 10);
            if (crypto_fd >= 0 || *arg < '0' || *arg > '9' || *end || fd < 3 ||
                fd > INT_MAX || !unix_socket((int)fd, SOCK_SEQPACKET)) {
                fprintf(stderr, "k3vm: invalid crypto descriptor\n");
                return 1;
            }
            crypto_fd = (int)fd;
        } else if (strcmp(argv[i], "--net-fd") == 0 && i + 1 < argc) {
            char *end;
            const char *arg = argv[++i];
            long fd = strtol(arg, &end, 10);
            if (net_fd >= 0 || *arg < '0' || *arg > '9' || *end || fd < 3 ||
                fd > INT_MAX || !unix_socket((int)fd, SOCK_DGRAM)) {
                fprintf(stderr, "k3vm: invalid network descriptor\n");
                return 1;
            }
            net_fd = (int)fd;
        } else if (strcmp(argv[i], "--framebuffer-wide") == 0) {
            wide_frame = true;
        } else if (strcmp(argv[i], "--framebuffer-fd") == 0 && i + 1 < argc) {
            char *end;
            const char *arg = argv[++i];
            long fd = strtol(arg, &end, 10);
            int flags;
            if (frame_fd >= 0 || *arg < '0' || *arg > '9' || *end || fd < 3 || fd > INT_MAX ||
                (flags = fcntl((int)fd, F_GETFL)) < 0 || (flags & O_ACCMODE) == O_RDONLY) {
                fprintf(stderr, "k3vm: invalid framebuffer descriptor\n");
                return 1;
            }
            frame_fd = (int)fd;
        } else if (strcmp(argv[i], "--control") == 0) {
            enable_control = true;
        } else if (strcmp(argv[i], "--no-io") == 0) {
            enable_io = false;
        } else if (strcmp(argv[i], "--no-syscalls") == 0) {
            enable_syscalls = false;
        } else if (strcmp(argv[i], "--uart-terminal") == 0) {
            terminal = true;
            enable_syscalls = false;
        } else if (strcmp(argv[i], "-s") == 0 ||
                   strcmp(argv[i], "--steps") == 0) {
            char *end = NULL;

            if (i + 1 >= argc) {
                usage(argv[0]);
                return 1;
            }
            max_steps = strtoull(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0') {
                fprintf(stderr, "%s: invalid step limit '%s'\n",
                        argv[0], argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "%s: unknown option '%s'\n", argv[0], argv[i]);
            usage(argv[0]);
            return 1;
        } else if (path == NULL) {
            path = argv[i];
        } else {
            usage(argv[0]);
            return 1;
        }
    }

    if (path == NULL || (sparse_trace && trace) || ((terminal || disk_path) && !enable_io)) {
        usage(argv[0]);
        return 1;
    }
    if (crypto_fd >= 0 && (!enable_io || crypto_fd == frame_fd || crypto_fd == net_fd)) {
        fprintf(stderr, "k3vm: crypto requires MMIO and a dedicated descriptor\n");
        return 1;
    }
    if (net_fd >= 0 && (!enable_io || net_fd == frame_fd)) {
        fprintf(stderr, "k3vm: K3NIC requires MMIO and a dedicated descriptor\n");
        return 1;
    }
    if ((frame_fd >= 0 || wide_frame) && !enable_io) {
        fprintf(stderr, "k3vm: framebuffer requires MMIO\n");
        return 1;
    }

    uint64_t entry_point = 0, load_base = 0;
    /* An explicit, larger VM budget also permits larger final images.
     * Keep the normal CLI bound even if the input advertises more cells. */
    bool large = memory_limit >= 128u * 1024u * 1024u;
    size_t capacity = large ? K3_LARGE_IMAGE_WORDS : K3_IMAGE_MAX_WORDS;
    bt_word *words = large ? malloc(capacity * sizeof(*words)) : default_image;
    if (!words) {
        fprintf(stderr, "%s: cannot allocate image storage\n", path);
        return 1;
    }
    if (!k3_image_read_info(path, words, capacity, &count, &load_base, &entry_point)) {
        if (large) free(words);
        return 1;
    }
    if (count == 0) {
        if (large) free(words);
        fprintf(stderr, "%s: no words to load\n", path);
        return 1;
    }

    if (enable_io) {
        k3_io_init();
        if (wide_frame) k3_io_set_wide_frame(true);
        if (crypto_fd >= 0) k3_io_set_crypto(crypto_request, &crypto_fd);
        if (net_fd >= 0) k3_io_set_network(net_send, net_receive, &net_fd);
        if (disk_path && !k3_io_disk_attach(disk_path)) {
            fprintf(stderr, "k3vm: disk unavailable, locked or invalid: %s\n", disk_path);
            if (large) free(words);
            return 1;
        }
        if (frame_fd >= 0) {
            signal(SIGPIPE, SIG_IGN);
            k3_io_set_frame_sink(send_frame, &frame_fd);
        }
    }
    k3_vm_callbacks callbacks = {
        .user = NULL,
        .on_step = sparse_trace ? trace_selected_pc : NULL,
        .on_stop = NULL,
        .on_syscall = enable_io && enable_syscalls ? k3_host_syscall : NULL,
        .on_mmio_read = enable_io ? k3_io_mmio_read : NULL,
        .on_mmio_write = enable_io ? k3_io_mmio_write : NULL,
    };
    k3_vm_init(&vm, &callbacks);
    if (!k3_vm_set_memory_limit(&vm, memory_limit) ||
        (enable_control && !k3_vm_enable_control(&vm, K3_CONTROL_BASE)) ||
        !k3_vm_load(&vm, words, count, load_base) || entry_point > K3_VM_MAX_ADDRESS ||
        !k3_vm_set_pc(&vm, (k3_addr)entry_point)) {
        if (large) free(words);
        fprintf(stderr, "%s: failed to load program\n", path);
        k3_vm_destroy(&vm);
        return 1;
    }

    if (large) free(words);
    if (stack_address) {
        k3_addr page = (stack_address - 1) / K3_PAGE_WORDS * K3_PAGE_WORDS;
        k3_addr pa; k3_page_fault fault;
        if (!k3_memory_translate(&vm.memory, vm.asid, page, K3_MEM_W, false, &pa, &fault) &&
            !k3_vm_map_page(&vm, vm.asid, page, page, K3_MEM_R | K3_MEM_W | K3_MEM_USER)) {
            k3_vm_destroy(&vm); return 1;
        }
        int64_t pointer; k3_address_to_value(stack_address, &pointer);
        bt_word_set_value(&vm.regs[7], pointer);
    }
    struct termios saved;
    terminal = terminal && isatty(STDIN_FILENO);
    if (terminal && !start_terminal(&saved)) {
        perror("k3vm: terminal setup");
        k3_vm_destroy(&vm);
        return 1;
    }
    status = run_program(&vm, max_steps, trace, terminal, &executed);
    if (terminal && tcsetattr(STDIN_FILENO, TCSANOW, &saved) != 0) {
        perror("k3vm: terminal restore");
        k3_vm_destroy(&vm);
        return 1;
    }

    if (dump_regs) {
        dump_registers(&vm);
    }
    if (dump_mem) {
        dump_memory(&vm);
    }
    if (!quiet) {
        k3_addr pc = status == K3_VM_RUNNING ? k3_vm_pc(&vm)
                                              : k3_vm_stop_pc(&vm);

        printf("status=%s steps=%llu pc=%llu",
               status_name(status),
               (unsigned long long)k3_vm_instruction_count(&vm),
               (unsigned long long)pc);
        if (status == K3_VM_TRAPPED) {
            printf(" reason=%s code=%d",
                   reason_name(k3_vm_trap_reason(&vm)),
                   (int)k3_vm_trap_code(&vm));
            if (vm.trap_reason == K3_TRAP_MEMORY)
                printf(" fault=%d address=%llu access=%u asid=%u", vm.fault.cause,
                    (unsigned long long)vm.fault.address, vm.fault.access, vm.fault.asid);
        }
        printf("\n");
    }

    k3_vm_destroy(&vm);
    if (enable_io && enable_syscalls) k3_syscall_reset();
    if (terminal_signal) return 128 + terminal_signal;
    switch (status) {
    case K3_VM_HALTED:
        return 0;
    case K3_VM_TRAPPED:
        return 2;
    default:
        return 3;
    }
}
