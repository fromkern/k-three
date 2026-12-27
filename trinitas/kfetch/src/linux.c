/* SPDX-License-Identifier: EUPL-1.2 */
#include "kfetch.h"
#include "ku_system.h"
#include "linux_logo.h"

#define USAGE "usage: kfetch [--plain] [--full] | kfetch --help\n"
#define RELEASE_LIMIT 512

static int report(const struct tr_io *io, const char *message)
{
    tr_write_all(io, 2, message, tr_strlen(message));
    return 1;
}

/* Accept a complete, printable NAME line from the guest's os-release.
 * Never interpret shell expansions or relay terminal control characters. */
static const char *os_name(const struct tr_io *io, char *data)
{
    long fd = tr_open_input(io->context, "/etc/os-release");
    long size = 0;
    long start = 0;
    long n = 0;
    if (fd < 0) return 0;
    while (size < RELEASE_LIMIT) {
        n = tr_read(io, fd, data + size, RELEASE_LIMIT - size);
        if (n <= 0) break;
        size += n;
    }
    if (tr_close_input(io->context, fd) || n < 0) return 0;
    while (start < size) {
        long end = start;
        while (end < size && data[end] != '\n') end++;
        if (end == RELEASE_LIMIT) break;
        if (end - start >= 5 && !tr_strncmp(data + start, "NAME=", 5)) {
            long i;
            start += 5;
            if (end > start && data[end - 1] == '\r') end--;
            if (start < end && (data[start] == '"' || data[start] == '\'')) {
                if (end - start < 2 || data[end - 1] != data[start]) return 0;
                start++;
                end--;
            }
            if (start == end || end - start > 64) return 0;
            for (i = start; i < end; i++)
                if (data[i] < 32 || data[i] > 126) return 0;
            data[end] = 0;
            return data + start;
        }
        start = end + 1;
    }
    return 0;
}

static void field(struct ku_report *out, int plain, const char *art, const char *label)
{
    if (out->used > 0) ku_add(out, "\n");
    if (!plain) {
        ku_add(out, art);
        ku_add(out, "\033[1;33m");
    }
    ku_add(out, label);
    if (!plain) ku_add(out, "\033[0m");
    ku_add(out, "  ");
}

static void memory(struct ku_report *out, long total, long unused, int plain)
{
    long used = total - unused;
    long percent = 0;
    ku_number(out, used);
    ku_add(out, " / ");
    ku_number(out, total);
    ku_add(out, " cells");
    if (!total) return;

    /* Compare against ceil(total * n / 100) without overflowing a word. */
    for (long n = 1; n <= 100; n++) {
        if (used < total / 100 * n + (total % 100 * n + 99) / 100) break;
        percent = n;
    }
    if (!plain) {
        ku_add(out, "  [\033[1;36m");
        for (int i = 0; i < 10; i++) {
            if (i == percent / 10) ku_add(out, "\033[90m");
            ku_add(out, i < percent / 10 ? "#" : "-");
        }
        ku_add(out, "\033[0m]");
    }
    ku_add(out, "  ");
    ku_number(out, percent);
    ku_add(out, "%");
}

static void terminal_name(struct ku_report *out, const char *term)
{
    if (!term || !*term) {
        ku_add(out, "(unset)");
        return;
    }
    for (int i = 0; term[i]; i++) {
        if (term[i] < 32 || term[i] > 126) {
            ku_add(out, "(non-printable)");
            return;
        }
    }
    ku_add(out, term);
}

static int query_cpu(struct k3_hwprobe_v1 *cpu)
{
    if (tr_hwprobe(cpu) || !cpu->online_cpus || cpu->word_trits != __K3_WORD_TRITS__ ||
        !cpu->registers || !cpu->page_cells || !cpu->ticks_per_second ||
        !cpu->instructions_per_tick) return 1;
    for (long i = 0; i < (long)sizeof(cpu->model); i++) {
        if (!cpu->model[i]) return i == 0;
        if (cpu->model[i] < 32 || cpu->model[i] > 126) return 1;
    }
    return 1;
}

static void details(struct ku_report *out, int plain, const struct tr_utsname *uts,
                    const struct tr_sysinfo *info, const struct k3_hwprobe_v1 *cpu)
{
    const char *pad = "                        ";
    field(out, plain, pad, "Hostname");
    ku_add(out, uts->nodename);
    field(out, plain, pad, "Build   ");
    ku_add(out, uts->version);
    field(out, plain, pad, "Page    ");
    ku_number(out, cpu->page_cells);
    ku_add(out, " cells");
    field(out, plain, pad, "Timer   ");
    ku_number(out, cpu->ticks_per_second);
    ku_add(out, " Hz, ");
    ku_number(out, cpu->instructions_per_tick);
    ku_add(out, " instructions per tick");
    field(out, plain, pad, "Free    ");
    ku_number(out, info->freeram * info->mem_unit);
    ku_add(out, " cells");
    field(out, plain, pad, "Shared  ");
    ku_number(out, info->sharedram * info->mem_unit);
    ku_add(out, " cells");
    field(out, plain, pad, "Buffers ");
    ku_number(out, info->bufferram * info->mem_unit);
    ku_add(out, " cells");
}

int kfetch_run(const struct tr_io *io, int argc, char **argv,
               const char *term, int plain)
{
    struct tr_utsname uts;
    struct tr_sysinfo info;
    struct k3_hwprobe_v1 cpu;
    struct ku_report out;
    char release[RELEASE_LIMIT];
    const char *os;
    long pid;
    int full = 0;

    if (argc == 2 && !tr_strcmp(argv[1], "--help"))
        return tr_write_all(io, 1, USAGE, tr_strlen(USAGE)) < 0;
    for (int i = 1; i < argc; i++) {
        if (!tr_strcmp(argv[i], "--plain")) plain = 1;
        else if (!tr_strcmp(argv[i], "--full")) full = 1;
        else {
            report(io, USAGE);
            return 2;
        }
    }
    if (ku_utsname(&uts)) return report(io, "kfetch: cannot read uname\n");
    if (ku_sysinfo(&info)) return report(io, "kfetch: cannot read sysinfo\n");
    if (query_cpu(&cpu)) return report(io, "kfetch: cannot read K3 CPU information\n");
    pid = tr_getpid();
    if (pid < 1) return report(io, "kfetch: cannot read PID\n");
    os = os_name(io, release);
    if (!os) return report(io, "kfetch: cannot read NAME from /etc/os-release\n");

    out.used = 0;
    field(&out, plain, TUX_ROW_1, "OS      ");
    ku_add(&out, os);
    field(&out, plain, TUX_ROW_2, "Kernel  ");
    ku_add(&out, uts.sysname);
    ku_add(&out, " ");
    ku_add(&out, uts.release);
    field(&out, plain, TUX_ROW_3, "Machine ");
    ku_add(&out, uts.machine);
    field(&out, plain, TUX_ROW_4, "CPU     ");
    ku_add(&out, cpu.model);
    ku_add(&out, " (");
    ku_number(&out, cpu.online_cpus);
    ku_add(&out, " online)");
    field(&out, plain, TUX_ROW_5, "ABI     ");
    ku_add(&out, "T");
    ku_number(&out, cpu.word_trits);
    ku_add(&out, " (");
    ku_number(&out, cpu.registers);
    ku_add(&out, " registers, ");
    ku_number(&out, cpu.word_trits);
    ku_add(&out, " trits each)");
    field(&out, plain, TUX_ROW_6, "Shell   ");
    ku_add(&out, "ksh (PID ");
    ku_number(&out, pid);
    ku_add(&out, ")");
    field(&out, plain, TUX_ROW_7, "Terminal");
    terminal_name(&out, term);
    field(&out, plain, TUX_ROW_8, "Uptime  ");
    ku_duration(&out, info.uptime);
    field(&out, plain, TUX_ROW_9, "Tasks   ");
    ku_number(&out, info.procs);
    field(&out, plain, TUX_ROW_10, "Load    ");
    ku_loads(&out, &info, "  ");
    field(&out, plain, TUX_ROW_11, "Memory  ");
    memory(&out, info.totalram * info.mem_unit, info.freeram * info.mem_unit, plain);
    field(&out, plain, TUX_ROW_12, "Swap    ");
    if (info.totalswap)
        memory(&out, info.totalswap * info.mem_unit, info.freeswap * info.mem_unit, plain);
    else ku_add(&out, "disabled");
    if (full) details(&out, plain, &uts, &info, &cpu);
    if (!plain)
        ku_add(&out, "\n                        "
                     "\033[41m  \033[43m  \033[42m  \033[46m  \033[44m  \033[45m  \033[0m");
    ku_add(&out, "\n");
    return ku_flush(io, &out);
}
