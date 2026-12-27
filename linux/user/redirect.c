/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_storage.h"
#include "trlinux.h"
#include "k3_jobs.h"
#include <asm/k3_process.h>

/* Linux open selectors are numeric UAPI values. Addition combines
 * disjoint selectors without applying a ternary lattice operation. */
#define K3_O_TRUNC  00001000
#define K3_O_APPEND 00002000

int k3_redirects_fd(int stage, int fd)
{
    struct k3_redirects *list = &redirects[stage];
    for (int i = 0; i < list->count; i++)
        if (list->items[i].fd == fd)
            return 1;
    return 0;
}

static long replace_fd(int from, int to)
{
    long ret;
    do {
        ret = tr_syscall(__NR_dup3, from, to, 0);
    } while (ret == -K3_EINTR);
    return ret;
}

/* PID 1 starts with three open console descriptors. Back up each
 * affected descriptor once. Forked stages own private descriptor tables
 * and pass a null saved array. The caller unwinds even a partial setup. */
int k3_redirect(int stage, int *saved)
{
    struct k3_redirects *list = &redirects[stage];

    for (int i = 0; i < list->count; i++) {
        struct k3_redirect *action = &list->items[i];
        int target = action->fd;
        long ret, opened, flags = 0;
        if (saved && saved[target] < 0) {
            ret = tr_syscall(__NR_dup, target, 0, 0);
            if (ret < 0)
                return ksh_path_error("dup", action->path, ret);
            saved[target] = ret;
        }
        if (target)
            flags = TR_O_WRONLY + TR_O_CREAT +
                    (action->append ? K3_O_APPEND : K3_O_TRUNC);
        do {
            opened = tr_open(action->path, flags, target ? 0666 : 0);
        } while (opened == -K3_EINTR);
        if (opened < 0)
            return ksh_path_error("ksh", action->path, opened);
        if (opened == target)
            continue;
        ret = replace_fd(opened, target);
        long closed = tr_close_input(0, opened);
        if (ret < 0)
            return ksh_path_error("dup3", action->path, ret);
        if (closed < 0)
            return ksh_path_error("close", action->path, closed);
    }
    return 0;
}

int k3_restore_fds(int *saved)
{
    int status = 0;
    for (int fd = 0; fd < 3; fd++) {
        if (saved[fd] < 0)
            continue;
        long ret = replace_fd(saved[fd], fd);
        if (ret < 0)
            status = ksh_path_error("dup3", "restore console", ret);
        ret = tr_close_input(0, saved[fd]);
        if (ret < 0)
            status = ksh_path_error("close", "saved descriptor", ret);
    }
    return status;
}
