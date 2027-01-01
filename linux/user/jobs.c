/* SPDX-License-Identifier: EUPL-1.2 */
/* Job control for the native T27 PID 1 console. Each pipeline is one
 * process group and all of its stages are direct children of the shell. */
#include "ksh_storage.h"
#include "trlinux.h"
#include "k3_jobs.h"
#ifdef K3_SERVICES
#include "kcontrol.h"
#endif
#include <asm/k3_process.h>

/* The native wait ABI has one Boolean trit per option. */
#define WAIT_NOHANG 1
#define WAIT_STOPPED 3
#define WAIT_CONTINUED 27
#define K3_O_CLOEXEC 02000000
#define K3_EAGAIN 11
#define K3_ECHILD 10

static int equal(const char *a, const char *b)
{
    return !tr_strcmp(a, b);
}

static void write_text(int fd, const char *text)
{
    tr_write_all(&terminal.raw, fd, text, tr_strlen(text));
}

static void write_number(int fd, long n)
{
    char digits[27];
    if (tr_format_long(n, digits, sizeof(digits)) >= 0)
        write_text(fd, digits);
}

static int failed(const char *message, long error)
{
    write_text(2, message);
    if (error < 0) {
        write_text(2, " ");
        write_number(2, error);
    }
    write_text(2, "\n");
    return 1;
}

static long decimal(const char *s)
{
    long value = 0;
    if (!*s)
        return -1;
    while (*s) {
        int digit = *s++ - '0';
        if (digit < 0 || digit > 9 || value > (TR_WORD_MAX - digit) / 10)
            return -1;
        value = 10 * value + digit;
    }
    return value;
}

long k3_last_pid(void)
{
    return jobs.last_pid;
}

static int terminal_group(int group)
{
    int actual = 0;
    long ret = tr_syscall(__NR_ioctl, jobs.console_fd, K3_TIOCSPGRP, (long)&group);
    if (!ret)
        ret = tr_syscall(__NR_ioctl, jobs.console_fd, K3_TIOCGPGRP, (long)&actual);
    if (ret || actual != group)
        return failed("ksh: foreground group", ret);
    return 0;
}

static int init_groups(void)
{
    long group;
    if (jobs.shell)
        return 0;
    group = tr_syscall(__NR_getpgrp, 0, 0, 0);
    if (group != tr_getpid())
        group = tr_syscall(__NR_setsid, 0, 0, 0);
    if (group <= 0)
        return failed("ksh: setsid", group);
    if (terminal_group(group))
        return 1;
    jobs.shell = group;
    return 0;
}

static void show(struct k3_job *job, int fd)
{
    write_text(fd, "[");
    write_number(fd, job->id);
    write_text(fd, "] ");
    if (!job->alive) write_text(fd, "Done");
    else if (job->stopped == job->alive) write_text(fd, "Stopped");
    else write_text(fd, "Running");
    write_text(fd, " ");
    write_number(fd, job->group);
    write_text(fd, " ");
    write_text(fd, job->label);
    write_text(fd, "\n");
}

/* A foreground task can be stopped between the gate and execve. Never
 * block the shell on its still-open error pipe. Drain the descriptor at
 * the final wait event if exec has not completed at the first read. */
static void exec_report(struct k3_job *job)
{
    long ret, error;
    if (job->exec_fd <= 0)
        return;
    do {
        ret = tr_syscall(__NR_read, job->exec_fd, (long)&error, 1);
    } while (ret == -K3_EINTR);
    if (ret == -K3_EAGAIN && job->alive)
        return;
    if (ret == 1)
        failed("run: execve", error);
    else if (ret)
        failed("run: read pipe", ret);
    tr_close_input(0, job->exec_fd);
    job->exec_fd = 0;
}

static int update(struct k3_job *job, int pid, int status)
{
    int i;
    for (i = 0; i < job->count; i++) {
        if (job->pid[i] != pid)
            continue;
        if (job->paused[i]) {
            job->paused[i] = 0;
            job->stopped--;
        }
        /* wait4 status is a numeric interchange record. */
        if (status == 65535)
            return 1;
        if (status % 256 == 127) {
            job->stop_signal = status / 256;
            job->paused[i] = 1;
            job->stopped++;
        } else {
            job->pid[i] = 0;
            job->alive--;
            if (!job->alive)
                exec_report(job);
            if (i == job->count - 1)
                job->status = status % 128 ? 128 + status % 128 : status / 256 % 256;
        }
        return 1;
    }
    return 0;
}

static long wait_event(int selector, int options, int *status)
{
    long pid;
    do {
        pid = tr_syscall(__NR_waitpid, selector, (long)status, options);
    } while (pid == -K3_EINTR);
    return pid;
}

void k3_collect(void)
{
    int i, status;
    long pid;
    if (!jobs.serial)
        return;
    for (i = 0; i < K3_JOBS; i++)
        if (jobs.slot[i].alive)
            break;
    /* The polled UART and several WNOHANG queries can all fit in one
     * guest tick. Give newly woken children a turn at command boundaries
     * without waiting for a running or stopped job to terminate. */
    if (i < K3_JOBS) {
        long ret = tr_syscall(__NR_sched_yield, 0, 0, 0);
        if (ret < 0)
            failed("jobs: sched_yield", ret);
    }
    for (;;) {
        pid = wait_event(-1, WAIT_NOHANG + WAIT_STOPPED + WAIT_CONTINUED, &status);
        if (pid <= 0) {
            if (pid < 0 && pid != -K3_ECHILD)
                failed("jobs: waitpid", pid);
            return;
        }
        for (i = 0; i < K3_JOBS; i++)
            if (jobs.slot[i].alive && update(&jobs.slot[i], pid, status))
                break;
    }
}

static int wait_group(struct k3_job *job)
{
    int status;
    while (job->alive > job->stopped) {
        long pid = wait_event(-job->group, WAIT_STOPPED + WAIT_CONTINUED, &status);
        if (pid <= 0 || !update(job, pid, status)) {
            failed("ksh: waitpid", pid);
            return 125;
        }
    }
    if (job->alive)
        return 128 + job->stop_signal;
    return job->status;
}

static void select_job(struct k3_job *job)
{
    if (!job->id)
        job->id = ++jobs.serial;
    jobs.selected = job->id;
}

static int foreground(struct k3_job *job)
{
    int status = wait_group(job);
    if (terminal_group(jobs.shell))
        status = 125;
    if (!job->alive) {
        job->id = 0;
    } else {
        select_job(job);
        show(job, 2);
    }
    return status;
}

static struct k3_job *find_job(const char *arg)
{
    long id = 0;
    struct k3_job *last = 0;
    int i;
    if (arg && !equal(arg, "%%") && !equal(arg, "%+")) {
        id = decimal(*arg == '%' ? arg + 1 : arg);
        if (id <= 0)
            return 0;
    }
    for (i = 0; i < K3_JOBS; i++) {
        struct k3_job *job = &jobs.slot[i];
        if (!job->alive)
            continue;
        if (id && job->id == id)
            return job;
        if (!id && job->id == jobs.selected)
            return job;
        if (!last || last->id < job->id)
            last = job;
    }
    return id ? 0 : last;
}

static int resume_job(struct ksh_command *cmd, int fg)
{
    struct k3_job *job;
    long ret;
    int i;
    if (cmd->argc > 2)
        return 2;
    job = find_job(cmd->argc == 2 ? cmd->args[1] : 0);
    if (!job)
        return failed("ksh: no such job", 0);
    if (fg && terminal_group(job->group))
        return 1;
    if (job->stopped) {
        ret = tr_syscall(__NR_kill, -job->group, K3_SIGCONT, 0);
        if (ret < 0) {
            if (fg)
                terminal_group(jobs.shell);
            return failed("ksh: SIGCONT", ret);
        }
        job->stopped = 0;
        for (i = 0; i < job->count; i++)
            job->paused[i] = 0;
    } else if (!fg) {
        return failed("bg: already running", 0);
    }
    select_job(job);
    if (fg)
        return foreground(job);
    show(job, 1);
    return 0;
}

static int signal_number(const char *arg)
{
    long sig;
    if (arg[0] == 'S' && arg[1] == 'I' && arg[2] == 'G')
        arg += 3;
    if (equal(arg, "HUP")) return 1;
    if (equal(arg, "INT")) return K3_SIGINT;
    if (equal(arg, "QUIT")) return 3;
    if (equal(arg, "KILL")) return K3_SIGKILL;
    if (equal(arg, "TERM")) return K3_SIGTERM;
    if (equal(arg, "STOP")) return K3_SIGSTOP;
    if (equal(arg, "CONT")) return K3_SIGCONT;
    if (equal(arg, "TSTP")) return 20;
    sig = decimal(arg);
    return sig >= 0 && sig <= 64 ? sig : -1;
}

static int send_signal(struct ksh_command *cmd)
{
    int index = 1, sig = K3_SIGTERM, result = 0;
    if (index < cmd->argc && cmd->args[index][0] == '-') {
        const char *name = cmd->args[index++] + 1;
        if (equal(name, "s") && index < cmd->argc)
            name = cmd->args[index++];
        sig = signal_number(name);
    }
    if (index == cmd->argc || sig < 0) {
        failed("usage: kill [-SIGNAL] PID|%JOB ...", 0);
        return 2;
    }
    while (index < cmd->argc) {
        const char *target = cmd->args[index++];
        struct k3_job *job = 0;
        long pid, ret;
        if (*target == '%') {
            job = find_job(target);
            if (!job) {
                result = failed("kill: no such job", 0);
                continue;
            }
            pid = -job->group;
        } else {
            pid = decimal(target);
            if (pid <= 0) {
                result = failed("kill: invalid PID", 0);
                continue;
            }
        }
        ret = tr_syscall(__NR_kill, pid, sig, 0);
        if (ret < 0)
            result = failed("kill:", ret);
        else if (job && sig == K3_SIGSTOP && wait_group(job) == 125 && job->alive)
            result = 1;
        else if (job && sig == K3_SIGTERM && job->stopped) {
            ret = tr_syscall(__NR_kill, pid, K3_SIGCONT, 0);
            if (ret < 0 && ret != -3)
                result = failed("kill: SIGCONT", ret);
        }
    }
    return result;
}

static int sleep_command(struct ksh_command *cmd)
{
    /* __kernel_timespec has a signed two-cell seconds field, then nsec. */
    struct k3_sleep {
        long low, high, nsec;
    } request;
    long ret;
    if (cmd->argc != 2 || (request.low = decimal(cmd->args[1])) < 0) {
        failed("usage: sleep SECONDS", 0);
        return 2;
    }
    request.high = 0;
    request.nsec = 0;
    ret = tr_syscall(__NR_nanosleep, (long)&request, 0, 0);
    if (ret < 0)
        return failed("sleep: nanosleep", ret);
    return 0;
}

static int external(const char *name)
{
    return equal(name, "run") || equal(name, "kwm") || equal(name, "kweb") ||
           equal(name, "i3") || equal(name, "tde") || name[0] == '/' || name[0] == '.';
}

static void label(struct k3_job *job, struct ksh_command *cmd)
{
    long n = tr_strlen(job->label);
    int i;
    for (i = 0; i < cmd->argc; i++) {
        const char *word = cmd->args[i];
        if (n && n + 3 < 243) {
            job->label[n++] = ' ';
            if (!i) {
                job->label[n++] = '|';
                job->label[n++] = ' ';
            }
        }
        while (*word && n < 242)
            job->label[n++] = *word++;
    }
    job->label[n] = 0;
}

static void close_fd(int fd)
{
    if (fd >= 0)
        tr_close_input(0, fd);
}

static void leave(int status)
{
    tr_syscall(__NR_exit, status, 0, 0);
    __builtin_trap();
}

struct launch {
    int gate[2], errors[2], stream[2], input;
};

static void stage(struct launch *fds, int group, int index)
{
    struct ksh_command *cmd = &shell_plan.commands[index];
    long ret;
    int byte, i;
#ifdef K3_SERVICES
    close_fd(KC_SEND);
    close_fd(KC_RECV);
#endif
    for (i = 0; i < K3_JOBS; i++)
        if (jobs.slot[i].exec_fd > 0)
            close_fd(jobs.slot[i].exec_fd);
    close_fd(fds->gate[1]);
    close_fd(fds->errors[0]);
    close_fd(fds->stream[0]);
    jobs.error_fd = fds->errors[1];
    /* Both sides call setpgid. Wait for EOF before executing user code:
     * the group must exist and own the console before the first read. */
    ret = tr_syscall(__NR_setpgid, 0, group, 0);
    if (ret < 0) {
        failed("ksh: child setpgid", ret);
        leave(125);
    }
    do {
        ret = tr_syscall(__NR_read, fds->gate[0], (long)&byte, 1);
    } while (ret == -K3_EINTR);
    close_fd(fds->gate[0]);
    if (ret)
        leave(125);
    if (fds->input >= 0) {
        ret = tr_syscall(__NR_dup3, fds->input, 0, 0);
        if (ret < 0) {
            failed("ksh: dup3 stdin", ret);
            leave(125);
        }
        close_fd(fds->input);
    }
    if (fds->stream[1] >= 0) {
        ret = tr_syscall(__NR_dup3, fds->stream[1], 1, 0);
        if (ret < 0) {
            failed("ksh: dup3 stdout", ret);
            leave(125);
        }
        close_fd(fds->stream[1]);
    }
    /* An explicit redirect overrides the endpoint installed by the pipe.
     * Replacing it also drops the last local reference to that endpoint. */
    if (k3_redirect(index, 0))
        leave(1);
    /* Pipe and file cells must not pass through the interactive CRLF handler. */
    shell_platform.io = terminal.raw;
    if (equal(cmd->args[0], "sleep"))
        leave(sleep_command(cmd));
    if (equal(cmd->args[0], "pause")) {
        ret = tr_syscall(__NR_pause, 0, 0, 0);
        leave(failed("pause:", ret));
    }
    leave(k3_shell_command(cmd));
}

static int start_job(struct k3_job *job, int first, int last, int background)
{
    struct launch fds;
    int i, status;
    long ret;
    *job = (struct k3_job){ 0 };
    fds.input = -1;
    fds.stream[0] = -1;
    fds.stream[1] = -1;
    fds.errors[0] = -1;
    fds.errors[1] = -1;
    ret = tr_syscall(__NR_pipe, (long)fds.gate, 0, 0);
    if (ret < 0)
        return failed("ksh: gate", ret);
    /* With 2> the child's own diagnostic must follow its new stderr. */
    if (!background && first == last && external(shell_plan.commands[first].args[0]) &&
        !k3_redirects_fd(first, 2)) {
        ret = tr_syscall(__NR_pipe2, (long)fds.errors, K3_O_CLOEXEC + TR_O_NONBLOCK, 0);
        if (ret < 0)
            goto abort;
    }
    for (i = first; i <= last; i++) {
        struct ksh_command *cmd = &shell_plan.commands[i];
        label(job, cmd);
        if (i < last) {
            ret = tr_syscall(__NR_pipe, (long)fds.stream, 0, 0);
            if (ret < 0)
                goto abort;
        }
        ret = tr_syscall(__NR_fork, 0, 0, 0);
        if (!ret)
            stage(&fds, job->group, i);
        if (ret < 0)
            goto abort;
        if (!job->group)
            job->group = ret;
        job->pid[job->count++] = ret;
        job->alive++;
        ret = tr_syscall(__NR_setpgid, ret, job->group, 0);
        if (ret < 0)
            goto abort;
        close_fd(fds.input);
        close_fd(fds.stream[1]);
        fds.input = fds.stream[0];
        fds.stream[0] = -1;
        fds.stream[1] = -1;
    }
    if (!background && terminal_group(job->group))
        goto abort;
    close_fd(fds.gate[0]);
    close_fd(fds.errors[1]);
    if (background) {
        select_job(job);
        jobs.last_pid = job->pid[job->count - 1];
        show(job, 2);
    }
    close_fd(fds.gate[1]);
    if (background)
        return 0;
    job->exec_fd = fds.errors[0];
    exec_report(job);
    return foreground(job);

abort:
    /* A failed setpgid can leave the last child outside the target
     * group. Account for every successful fork individually. */
    for (i = 0; i < job->count; i++)
        tr_syscall(__NR_kill, job->pid[i], K3_SIGKILL, 0);
    close_fd(fds.input);
    close_fd(fds.stream[0]);
    close_fd(fds.stream[1]);
    close_fd(fds.errors[0]);
    close_fd(fds.errors[1]);
    close_fd(fds.gate[0]);
    close_fd(fds.gate[1]);
    for (i = 0; i < job->count; i++)
        wait_event(job->pid[i], 0, &status);
    job->alive = 0;
    terminal_group(jobs.shell);
    failed("ksh: launch", ret);
    return 125;
}

static int job_command(const char *word)
{
#ifdef K3_SERVICES
    if (kc_command(word)) return 1;
#endif
    return equal(word, "jobs") || equal(word, "fg") ||
           equal(word, "bg") || equal(word, "kill");
}

static int parent_command(struct ksh_command *cmd)
{
    const char *name = cmd->args[0];
    if (equal(name, "kill"))
        return send_signal(cmd);
    if (equal(name, "fg") || equal(name, "bg"))
        return resume_job(cmd, equal(name, "fg"));
    if (!equal(name, "jobs"))
        return k3_shell_command(cmd);
    if (cmd->argc != 1)
        return 2;
    for (int i = 0; i < K3_JOBS; i++) {
        struct k3_job *job = &jobs.slot[i];
        if (job->id)
            show(job, 1);
        if (!job->alive)
            job->id = 0;
    }
    return 0;
}

static int local_command(int index)
{
    struct ksh_command *cmd = &shell_plan.commands[index];
    int saved[3] = { -1, -1, -1 };
    int status;
    struct tr_io interactive;

    if (!redirects[index].count)
        return parent_command(cmd);
    interactive = shell_platform.io;
    status = k3_redirect(index, saved);
    if (!status) {
        if (saved[0] >= 0) {
            /* File input is raw. Keep the original UART for fg ioctls. */
            shell_platform.io = terminal.raw;
            jobs.console_fd = saved[0];
        }
        status = parent_command(cmd);
    }
    jobs.console_fd = 0;
    shell_platform.io = interactive;
    if (k3_restore_fds(saved))
        return 125;
    return status;
}

int k3_execute(int first, int last)
{
    const char *name = shell_plan.commands[first].args[0];
    int background = shell_plan.commands[last].pipe_next == K3_ASYNC;
    int i;
    struct k3_job *slot = 0;
    k3_collect();
    if (first != last || background) {
        for (i = first; i <= last; i++)
            if (job_command(shell_plan.commands[i].args[0]))
                return failed("ksh: job commands require the parent shell", 0);
    } else if (!external(name) && !equal(name, "sleep") && !equal(name, "pause")) {
        return local_command(first);
    }
    if (init_groups())
        return 125;
    for (i = 0; i < K3_JOBS; i++) {
        if (!jobs.slot[i].alive) {
            slot = &jobs.slot[i];
            break;
        }
    }
    if (!slot)
        return failed("ksh: job capacity exceeded", 0);
    if (slot->id)
        show(slot, 2);
    return start_job(slot, first, last, background);
}
