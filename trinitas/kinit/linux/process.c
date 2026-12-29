/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

#define CLOEXEC 02000000
#define NOHANG 1
#define STOPPED 3
#define CONTINUED 27

long km_now(void)
{
    return tr_syscall(__NR_k3_uptime, 0, 0, 0);
}

void km_console(const char *s)
{
    tr_write_all(&manager.io, 2, s, tr_strlen(s));
}

void km_log(int i, int level, const char *event, long value)
{
    char line[KI_LOG_MESSAGE];
    long n = tr_strlen(event);
    if (n + 28 >= KI_LOG_MESSAGE) return;
    tr_memcpy(line, event, n);
    line[n++] = ' ';
    if (tr_format_long(value, line + n, sizeof(line) - n) < 0) return;
    ki_log_write(&km_journal, km_now(), level, i < 0 ? "kinit" : km_units[i].name, line);
    if (level >= KI_LOG_ERROR || (manager.log_console && level >= km_journal.threshold)) {
        km_console(i < 0 ? "kinit" : km_units[i].name);
        km_console(": "); km_console(line); km_console("\n");
    }
}

static void close_fd(int fd)
{
    if (fd >= 0) tr_close_input(0, fd);
}

static long read_fd(int fd, void *buf, long n)
{
    long r;
    do { r = tr_syscall(__NR_read, fd, (long)buf, n); } while (r == -KM_EINTR);
    return r;
}

static long wait_child(long pid, int *status, int flags)
{
    long r;
    do { r = tr_syscall(__NR_waitpid, pid, (long)status, flags); } while (r == -KM_EINTR);
    return r;
}

static long foreground(long pid, int delegate)
{
    int group = pid;
    return tr_syscall(__NR_ioctl, 0, delegate ? K3_TIOCSOWNER : K3_TIOCSPGRP, (long)&group);
}

struct launch {
    int gate[2], error[2], request[2], reply[2];
};

static void child(int i, struct launch *f, struct ki_service *unit)
{
    char *argv[KI_MAX_ARGS + 1], *envp[KM_ENV + 3];
    long result;
    int j, gate;
    close_fd(f->error[0]);
    close_fd(f->gate[1]);
    close_fd(manager.request);
    close_fd(manager.response);
    result = read_fd(f->gate[0], &gate, 1);
    close_fd(f->gate[0]);
    /* A live notify service changes pipe allocation order. Save both
     * sources before mapping either destination, including source == dest.
     * The manager holds at most two fds per unit plus stdio and this launch. */
    if (!result && (i == manager.console || unit->type == KM_NOTIFY)) {
        int console = i == manager.console;
        int first = console ? f->request[1] : f->reply[1];
        int second = console ? f->reply[0] : f->request[0];
        int dest = console ? KC_SEND : KC_NOTIFY;
        int tmp = 2 * KM_MAX + 12;
        if (f->error[1] == dest || f->error[1] == dest + 1) {
            result = tr_syscall(__NR_dup3, f->error[1], tmp + 2, CLOEXEC);
            if (result >= 0) f->error[1] = tmp + 2;
        }
        if (result >= 0) result = tr_syscall(__NR_dup3, first, tmp, CLOEXEC);
        if (result >= 0) result = tr_syscall(__NR_dup3, second, tmp + 1, CLOEXEC);
        if (result >= 0) result = tr_syscall(__NR_dup3, tmp, dest, 0);
        if (result >= 0) result = tr_syscall(__NR_dup3, tmp + 1, console ? KC_RECV : KC_CONFIG, 0);
    }
    if (result >= 0) {
        for (j = 0; j < unit->argc; j++) argv[j] = unit->args[j];
        argv[j] = 0;
        /* The recovery console has its own bounded startup environment. */
        for (j = 0; i != manager.console && j < manager.envc; j++) envp[j] = manager.env[j];
        if (unit->type == KM_NOTIFY) {
            envp[j++] = KC_NOTIFY_ENV;
            envp[j++] = KC_CONFIG_ENV;
        }
        envp[j] = 0;
        result = tr_syscall(__NR_execve, (long)argv[0], (long)argv, (long)envp);
    }
    tr_write_all(&manager.io, f->error[1], (const char *)&result, 1);
    tr_syscall(__NR_exit, 126, 0, 0);
    __builtin_trap();
}

static void restore_console(void)
{
    long pid = manager.state[manager.console].life.pid;
    if (pid > 0) {
        long r = foreground(pid, 0);
        if (!r) r = tr_syscall(__NR_kill, -pid, KM_CONT, 0);
        if (r) km_log(manager.console, KI_LOG_ERROR, "restore UART", r);
    }
}

/* Each launch must explicitly negotiate one-shot or streaming readiness. */
static long readiness(int fd, long timeout)
{
    long start = km_now(), ready;
    if (start < 0) return start;
    for (;;) {
        long r = read_fd(fd, &ready, 1);
        if (r == 1) return ready == KC_READY || ready == KC_STREAM ? ready : -TR_LINUX_EIO;
        if (!r) return -TR_LINUX_EIO;
        if (r != -KM_EAGAIN) return r;
        if (km_now() - start >= timeout) return -KM_ETIMEDOUT;
        tr_syscall(__NR_sched_yield, 0, 0, 0);
    }
}

static long launch(int i, struct ki_service *unit)
{
    struct launch f;
    long pid, r, error;
    int status;
    f.error[0] = f.error[1] = f.gate[0] = f.gate[1] = -1;
    f.request[0] = f.request[1] = f.reply[0] = f.reply[1] = -1;
    r = tr_syscall(__NR_pipe2, (long)f.error, CLOEXEC, 0);
    if (r < 0) goto done;
    r = tr_syscall(__NR_pipe2, (long)f.gate, CLOEXEC, 0);
    if (r < 0) goto done;
    if (i == manager.console) {
        r = tr_syscall(__NR_pipe2, (long)f.request, CLOEXEC + TR_O_NONBLOCK, 0);
        if (r < 0) goto done;
        r = tr_syscall(__NR_pipe2, (long)f.reply, CLOEXEC, 0);
        if (r < 0) goto done;
    } else if (unit->type == KM_NOTIFY) {
        r = tr_syscall(__NR_pipe2, (long)f.request, CLOEXEC + TR_O_NONBLOCK, 0);
        if (r < 0) goto done;
        r = tr_syscall(__NR_pipe2, (long)f.reply, CLOEXEC + TR_O_NONBLOCK, 0);
        if (r < 0) goto done;
    }
    pid = tr_syscall(__NR_fork, 0, 0, 0);
    if (!pid) child(i, &f, unit);
    r = pid;
    if (pid < 0) goto done;
    close_fd(f.error[1]); f.error[1] = -1;
    r = tr_syscall(__NR_setpgid, pid, pid, 0);
    if (!r && (i == manager.console || i == manager.desktop))
        r = foreground(pid, i == manager.console);
    if (r < 0) goto abort_child;
    close_fd(f.gate[1]); f.gate[1] = -1;
    /* EOF from the close-on-exec writer, not fork alone, acknowledges exec. */
    r = read_fd(f.error[0], &error, 1);
    if (r != 0) {
        if (r > 0) r = error;
        goto abort_child;
    }
    if (i == manager.console) {
        manager.request = f.request[0]; f.request[0] = -1;
        manager.response = f.reply[1]; f.reply[1] = -1;
    } else if (unit->type == KM_NOTIFY) {
        close_fd(f.reply[1]); f.reply[1] = -1;
        r = readiness(f.reply[0], unit->start_timeout);
        if (r == KC_READY && manager.state[i].watchdog) r = -TR_LINUX_EIO;
        if (r < 0) goto abort_child;
        if (r == KC_STREAM) {
            struct km_state *s = &manager.state[i];
            s->events = f.reply[0]; f.reply[0] = -1;
            s->commands = f.request[1]; f.request[1] = -1;
            s->heartbeat = km_now();
            s->armed = s->heartbeat;
            s->checked = 0;
        }
    }
    r = pid;
    goto done;
abort_child:
    tr_syscall(__NR_kill, pid, KM_KILL, 0);
    wait_child(pid, &status, 0);
    if (i == manager.desktop) restore_console();
done:
    close_fd(f.error[0]); close_fd(f.error[1]);
    close_fd(f.gate[0]); close_fd(f.gate[1]);
    close_fd(f.request[0]); close_fd(f.request[1]);
    close_fd(f.reply[0]); close_fd(f.reply[1]);
    return r;
}

/* ExecReload is a separate, synchronous process. It cannot inherit the
 * control pipes, own the UART, or replace the supervised process group. */
int km_reload_unit(int i)
{
    struct ki_service hook;
    struct ki_config_error error;
    long pid, r, began;
    int status;
    if (!km_active(i) || !km_reload[i][0]) return km_error("active ExecReload hook required");
    if (km_hook(km_reload[i], &hook, &error)) return km_error(error.message);
    pid = launch(-1, &hook);
    if (pid < 0) return km_error("cannot launch ExecReload");
    began = km_now();
    for (;;) {
        r = wait_child(pid, &status, NOHANG);
        if (r == pid) break;
        if (r < 0) return km_error("ExecReload wait failed");
        if (km_units[i].start_timeout && km_now() - began >= km_units[i].start_timeout) {
            tr_syscall(__NR_kill, -pid, KM_KILL, 0);
            wait_child(pid, &status, 0);
            return km_error("ExecReload timed out");
        }
        tr_syscall(__NR_sched_yield, 0, 0, 0);
    }
    km_log(i, status ? KI_LOG_WARN : KI_LOG_INFO, "reload wait status", status);
    if (status) return km_error("ExecReload failed");
    return 0;
}

int km_signal(int i, int sig)
{
    long pid = manager.state[i].life.pid;
    if (pid <= 1) return -1;
    if (i == manager.desktop && sig == KM_CONT && manager.state[i].life.desired &&
        foreground(pid, 0)) return -1;
    return tr_syscall(__NR_kill, -pid, sig, 0);
}

static int perform(int i, int action)
{
    struct km_state *state = &manager.state[i];
    long result;
    if (action == KI_ACTION_SPAWN) {
        result = launch(i, &km_units[i]);
        if (ki_life_spawn_result(&state->life, result, km_now()) < 0) return -1;
        km_log(i, result > 0 ? KI_LOG_INFO : KI_LOG_ERROR,
               result > 0 ? "started PID" : "launch failed", result);
        state->result = result < 0 ? result : 0;
        if (result < 0) return -1;
        state->launches++;
        if (km_units[i].type == KM_NOTIFY) {
            if (ki_life_ready(&state->life, result, km_now()) < 0) return -1;
            km_log(i, KI_LOG_INFO, "ready PID", result);
        }
    } else if (action == KI_ACTION_TERM || action == KI_ACTION_KILL) {
        result = km_signal(i, action == KI_ACTION_TERM ? KM_TERM : KM_KILL);
        if (!result && action == KI_ACTION_TERM) km_signal(i, KM_CONT);
        if (ki_life_signal_result(&state->life, result == 0, km_now()) < 0) return -1;
        if (result && result != -3) return -1;
    } else if (action < 0) return -1;
    return 0;
}

static int collect(void)
{
    int status, i;
    long pid = wait_child(-1, &status, NOHANG + STOPPED + CONTINUED);
    if (pid <= 0) return pid == -KM_ECHILD ? 0 : pid;
    for (i = 0; i < manager.count; i++) {
        struct km_state *state = &manager.state[i];
        if (state->life.pid != pid) continue;
        if (status == 65535 || status % 256 == 127) {
            state->frozen = status != 65535;
            km_log(i, KI_LOG_INFO, state->frozen ? "stopped PID" : "continued PID", pid);
            if (state->frozen && i == manager.desktop) restore_console();
            return 1;
        }
        km_disconnect(i);
        state->frozen = 0;
        state->result = status % 128 ? 128 + status % 128 : status / 256 % 256;
        km_log(i, status ? KI_LOG_WARN : KI_LOG_INFO, "exit status", state->result);
        if (ki_life_reaped(&state->life, pid, status == 0, km_now()) < 0) return -1;
        if (i == manager.console) {
            close_fd(manager.request); close_fd(manager.response);
            manager.request = manager.response = -1;
            if (foreground(1, 1)) return -1;
        } else if (i == manager.desktop) restore_console();
        return 1;
    }
    km_log(-1, KI_LOG_INFO, "adopted child event", pid);
    return 1;
}

/* A successful kill(2) only queues the signal. Publish the new state
 * after waitpid reports the transition for the supervised leader. */
int km_freeze(int i, int frozen)
{
    struct km_state *s = &manager.state[i];
    long pid = s->life.pid, began = km_now();
    if (pid <= 1 || km_signal(i, frozen ? KM_STOP : KM_CONT))
        return km_error("cannot signal process group");
    while (s->frozen != frozen) {
        if (collect() < 0 || s->life.pid != pid) return km_error("service exited during transition");
        if (s->frozen == frozen) break;
        if (km_now() - began >= s->life.policy.stop_timeout) return km_error("signal transition timed out");
        tr_syscall(__NR_sched_yield, 0, 0, 0);
    }
    return 0;
}

int km_active(int i)
{
    int state = manager.state[i].life.state;
    return state == KI_LIFE_RUNNING ||
           (state == KI_LIFE_COMPLETED && (!KM_SERVICE(km_units[i].type) || km_units[i].type == KI_ONESHOT));
}

static int settle(int i)
{
    struct ki_life *life = &manager.state[i].life;
    while (life->pid > 0) {
        if (collect() < 0 || perform(i, ki_life_tick(life, km_now()))) return -1;
        if (life->pid) tr_syscall(__NR_sched_yield, 0, 0, 0);
    }
    return 0;
}

static int stop_one(int i)
{
    struct ki_life *life = &manager.state[i].life;
    if (perform(i, ki_life_stop(life, 0, km_now()))) return -1;
    return settle(i);
}

int km_stop(int i)
{
    int marked[KM_MAX], at, j;
    for (j = 0; j < manager.count; j++) marked[j] = j == i;
    for (at = 0; at < manager.count; at++) {
        int k = manager.order[at];
        for (j = 0; j < km_units[k].requires_count; j++) {
            int dep = km_lookup(km_units[k].requires[j]);
            if (dep >= 0 && marked[dep]) marked[k] = 1;
        }
    }
    if (marked[manager.console]) return km_error("cannot stop the control console");
    for (at = manager.count - 1; at >= 0; at--) {
        int k = manager.order[at];
        if (marked[k] && stop_one(k)) return km_error("stop failed");
    }
    return 0;
}

static int start_one(int i)
{
    struct ki_life *life = &manager.state[i].life;
    int j;
    if (manager.state[i].masked) return -1;
    for (j = 0; j < km_units[i].requires_count; j++) {
        int dep = km_lookup(km_units[i].requires[j]);
        if (dep < 0 || !km_active(dep)) return -1;
    }
    if (km_active(i)) return 0;
    if (KM_TRIGGER(km_units[i].type)) {
        long now = km_now();
        if (now < 0 || km_triggers[i].delay > KI_T27_MAX - now) return -1;
        manager.state[i].present = 0;
        manager.state[i].checked = -1;
        manager.state[i].last_trigger = -1;
        life->state = KI_LIFE_COMPLETED;
        life->since = now;
        return 0;
    }
    if (km_units[i].type == KI_TARGET) {
        life->state = KI_LIFE_COMPLETED;
        life->since = km_now();
        km_log(i, KI_LOG_INFO, "reached target at ms", life->since);
        return 0;
    }
    if (perform(i, ki_life_start(life, km_now()))) return -1;
    if (km_units[i].type == KI_ONESHOT && settle(i)) return -1;
    return km_active(i) ? 0 : -1;
}

int km_plan(int root, int *selected)
{
    int order[KM_MAX], n, j, k;
    struct ki_config_error error;
    int multi = km_lookup("multi-user.target");
    if (root < 0 || root >= manager.count || multi < 0) return km_error("unknown target");
    if (ki_order(km_units, manager.count, km_units[root].name, order, &n, &error))
        return km_error(error.message);
    for (j = 0; j < manager.count; j++) selected[j] = 0;
    for (j = 0; j < n; j++) selected[order[j]] = 1;
    if (selected[multi]) {
        for (j = 0; j < manager.count; j++) {
            if (!manager.state[j].enabled || manager.state[j].masked) continue;
            if (ki_order(km_units, manager.count, km_units[j].name, order, &n, &error))
                return km_error(error.message);
            for (k = 0; k < n; k++) selected[order[k]] = 1;
        }
    }
    return 0;
}

int km_start(int root, int isolate)
{
    int selected[KM_MAX], j, k;
    if (root < 0 || root >= manager.count) return km_error("unknown target");
    if (manager.state[root].masked) return km_error("unit masked");
    if (same(km_units[root].name, "poweroff.target") || same(km_units[root].name, "reboot.target")) {
        manager.power = same(km_units[root].name, "poweroff.target") ? KM_POWEROFF : KM_REBOOT;
        return 0;
    }
    if (same(km_units[root].name, "shutdown.target")) return km_error("use halt, poweroff or reboot");
    if (km_plan(root, selected)) return 2;
    if (isolate) {
        if (!selected[manager.console]) return km_error("target lacks console");
        for (j = 0; j < manager.count; j++)
            if (selected[j] && manager.state[j].masked) return km_error("masked dependency");
        for (j = manager.count - 1; j >= 0; j--) {
            k = manager.order[j];
            if (!selected[k] && stop_one(k)) return km_error("isolation failed");
        }
    }
    for (j = 0; j < manager.count; j++) {
        k = manager.order[j];
        if (selected[k] && start_one(k)) {
            km_log(k, KI_LOG_WARN, "start failed, state", manager.state[k].life.state);
            if (k == root) return km_error("start failed");
        }
    }
    return 0;
}

int km_power(long command)
{
    struct k3_reboot_tail tail;
    int j;
    for (j = manager.count - 1; j >= 0; j--)
        if (stop_one(manager.order[j])) return -1;
    if (tr_syscall(__NR_sync, 0, 0, 0)) return -1;
    if (command == KM_SOFT_REBOOT) {
        /* kill(-1) from global init also covers orphaned background jobs.
         * Reap them before a fresh userspace takes ownership of the UART. */
        int status;
        long r;
        if (tr_getpid() != 1) return -1;
        r = tr_syscall(__NR_kill, -1, KM_KILL, 0);
        if (r < 0 && r != -3) return -1;
        do { r = wait_child(-1, &status, 0); } while (r > 0);
        if (r != -KM_ECHILD) return -1;
        return km_exec_init(0);
    }
    tail.command = command;
    tail.argument = 0;
    return tr_syscall(__NR_reboot, 0xfee1dead, 672274793, (long)&tail);
}

static int event_loop(void)
{
    long got, now;
    int i, events, received = 0;
    for (;;) {
        do { events = collect(); } while (events > 0);
        if (events < 0) return -1;
        if (manager.request < 0) received = 0;
        now = km_now();
        for (i = 0; i < manager.count; i++) {
            struct ki_life *life = &manager.state[i].life;
            if (life->state == KI_LIFE_INACTIVE || life->state == KI_LIFE_COMPLETED) continue;
            if (km_units[i].type == KM_NOTIFY) km_monitor(i, now);
            if (perform(i, ki_life_tick(life, now)) && life->state != KI_LIFE_BACKOFF)
                km_log(i, KI_LOG_ERROR, "lifecycle error in state", life->state);
        }
        if (manager.trigger_count) km_poll_triggers();
        /* A burst of shell exits must not take down PID 1. Wait until
         * the configured rate-limit window has actually elapsed. */
        struct ki_life *shell = &manager.state[manager.console].life;
        if (shell->state == KI_LIFE_FAILED && now - shell->window_since >= shell->policy.restart_window)
            perform(manager.console, ki_life_start(shell, now));
        if (manager.request >= 0) {
            got = read_fd(manager.request, (char *)&manager.input + received,
                          sizeof(manager.input) - received);
            if (got > 0) received += got;
            if (got < 0 && got != -KM_EAGAIN) return -1;
            if (received == sizeof(manager.input)) {
                received = 0;
                km_output.length = 0;
                km_output.status = km_dispatch();
                if (km_output.length > KC_REPLY) {
                    km_output.length = 0;
                    km_output.status = km_error("reply exceeds capacity");
                }
                if (manager.power) return km_power(manager.power);
                if (tr_write_all(&manager.io, manager.response, (const char *)&km_output,
                                 2 + km_output.length) < 0)
                    km_log(-1, KI_LOG_WARN, "lost control reply", km_output.status);
            }
        }
        tr_syscall(__NR_sched_yield, 0, 0, 0);
    }
}

void tr_linux_start(int argc, char **argv, char **envp)
{
    long result;
    (void)envp;
    if (tr_native_io(&manager.io) || tr_getpid() != 1) {
        tr_syscall(__NR_exit, 125, 0, 0);
        __builtin_trap();
    }
    if (argc == 2 && same(argv[1], "--restore")) {
        if (!km_restore()) result = event_loop();
        else result = -1;
        goto failure;
    }
    manager.request = manager.response = -1;
    manager.watchdogs = 1;
    manager.began = km_now();
    ki_log_init(&km_journal, KI_LOG_INFO);
    km_console("Trinitas kinit (PID 1)\n");
    result = tr_syscall(__NR_getpgrp, 0, 0, 0);
    if (result != 1) result = tr_syscall(__NR_setsid, 0, 0, 0);
    if (result == 1 && manager.began >= 0 && !km_load(1)) {
        km_preferences();
        if (km_start(manager.default_target, 0) || !km_active(manager.console)) {
            km_console("kinit: default activation failed, starting control console\n");
            if (km_start(manager.console, 0)) goto failure;
        }
        manager.ready = km_now();
        result = event_loop();
    }
failure:
    km_console("kinit: supervisor failure\n");
    if (km_output.length) tr_write_all(&manager.io, 2, km_output.text, km_output.length);
    km_log(-1, KI_LOG_ERROR, "result", result);
    tr_syscall(__NR_exit, 125, 0, 0);
    __builtin_trap();
}
