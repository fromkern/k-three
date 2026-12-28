/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

/* A fork snapshot streams native cells to the same /init executable.
 * No state file, shell-provided pathname or manager pointers cross exec.
 * At most two fds per managed unit plus stdio and the snapshot pipe. */
#define SNAPSHOT (2 * KM_MAX + 12)
#define SCRATCH (SNAPSHOT + 1)
#define CLOEXEC 02000000

static int inherit(int fd, int flags)
{
    if (fd < 3 || fd >= SNAPSHOT) return -1;
    if (tr_syscall(__NR_dup3, fd, SCRATCH, CLOEXEC) < 0) return -1;
    long r = tr_syscall(__NR_dup3, SCRATCH, fd, flags);
    tr_close_input(0, SCRATCH);
    return r < 0 ? -1 : 0;
}

static int preserve_channels(int flags)
{
    int bad = inherit(manager.request, flags);
    if (inherit(manager.response, flags)) bad = 1;
    for (int i = 0; i < manager.count; i++) {
        struct km_state *s = &manager.state[i];
        if (!s->events) continue;
        if (inherit(s->events, flags)) bad = 1;
        if (inherit(s->commands, flags)) bad = 1;
    }
    return bad;
}

static int transfer(int fd, int writing, void *data, long size)
{
    char *cells = data;
    while (size > 0) {
        long n = tr_syscall(writing ? __NR_write : __NR_read, fd, (long)cells, size);
        if (n == -KM_EINTR) continue;
        if (n <= 0 || n > size) return -1;
        cells += n;
        size -= n;
    }
    return 0;
}

static int snapshot(int fd, int writing)
{
    long count;
    if (transfer(fd, writing, &manager, sizeof(manager))) return -1;
    count = manager.count;
    if (count < 1 || count > KM_MAX || manager.console < 0 || manager.console >= count ||
        manager.desktop < 0 || manager.desktop >= count || manager.default_target < 0 ||
        manager.default_target >= count || manager.envc < 0 || manager.envc > KM_ENV) return -1;
    if (transfer(fd, writing, km_units, count * sizeof(km_units[0])) ||
        transfer(fd, writing, km_triggers, count * sizeof(km_triggers[0])) ||
        transfer(fd, writing, km_description, count * KM_DESCRIPTION) ||
        transfer(fd, writing, km_reload, count * KC_TEXT) ||
        transfer(fd, writing, km_override, count * KM_OVERRIDE) ||
        transfer(fd, writing, &km_journal, sizeof(km_journal))) return -1;
    return 0;
}

static int reap_writer(long pid)
{
    int status;
    long r;
    do { r = tr_syscall(__NR_waitpid, pid, (long)&status, 0); } while (r == -KM_EINTR);
    return r != pid || status;
}

int km_exec_init(int restore)
{
    char *args[3], *env[1];
    args[0] = "/init";
    args[1] = restore ? "--restore" : 0;
    args[2] = 0;
    env[0] = 0;
    return tr_syscall(__NR_execve, (long)args[0], (long)args, (long)env);
}

int km_reexec(void)
{
    int pipe[2];
    long pid;
    if (tr_getpid() != 1 || km_journal.sink || km_journal.sink_context)
        return km_error("cannot transfer manager state");
    if (tr_syscall(__NR_pipe2, (long)pipe, CLOEXEC, 0))
        return km_error("cannot create snapshot pipe");
    pid = tr_syscall(__NR_fork, 0, 0, 0);
    if (!pid) {
        long header[5];
        int bad;
        tr_close_input(0, pipe[0]);
        header[0] = 1;
        header[1] = sizeof(manager);
        header[2] = sizeof(km_units[0]);
        header[3] = sizeof(km_journal);
        header[4] = tr_getpid();
        tr_memset((char *)&manager.io, 0, sizeof(manager.io));
        bad = transfer(pipe[1], 1, header, sizeof(header)) || snapshot(pipe[1], 1);
        tr_syscall(__NR_exit, bad, 0, 0);
        __builtin_trap();
    }
    tr_close_input(0, pipe[1]);
    if (pid > 0 && tr_syscall(__NR_dup3, pipe[0], SNAPSHOT, 0) >= 0) {
        if (!preserve_channels(0)) km_exec_init(1);
        /* Only a failed exec returns to the original address space. */
        preserve_channels(CLOEXEC);
        tr_close_input(0, SNAPSHOT);
    }
    tr_close_input(0, pipe[0]);
    if (pid > 0) {
        tr_syscall(__NR_kill, pid, KM_KILL, 0);
        reap_writer(pid);
    }
    return km_error("manager reexecution failed");
}

int km_restore(void)
{
    long header[5];
    if (transfer(SNAPSHOT, 0, header, sizeof(header)) || header[0] != 1 ||
        header[1] != (long)sizeof(manager) || header[2] != (long)sizeof(km_units[0]) ||
        header[3] != (long)sizeof(km_journal) || header[4] <= 1) return -1;
    if (snapshot(SNAPSHOT, 0) || tr_native_io(&manager.io)) return -1;
    tr_close_input(0, SNAPSHOT);
    if (reap_writer(header[4]) || preserve_channels(CLOEXEC)) return -1;
    km_log(-1, KI_LOG_INFO, "reexecuted PID", tr_getpid());
    /* Acknowledge the pending request from the replacement image only. */
    km_output.status = 0;
    km_output.length = 0;
    return tr_write_all(&manager.io, manager.response, (const char *)&km_output, 2) == 2 ? 0 : -1;
}
