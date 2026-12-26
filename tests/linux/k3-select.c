// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/poll.h>
#include <linux/fdtable.h>

/* upstream select helpers */

static struct files_struct files;
static struct task_struct subject;
static struct thread_info binding;
static unsigned long open_words[3], in[3], out[3], ex[3];

int main(void)
{
    struct thread_info *saved = current_thread_info();
    fd_set_bits masks = { .in = in, .out = out, .ex = ex };
    struct timespec64 remaining = { { 1, 0 }, 999999999 };
    struct pollfd poll = { .fd = 12 };
    struct restart_block restart;

    if (k3_select_slack(&remaining, false) != 1999999 ||
        k3_select_slack(&remaining, true) != 9999999)
        return 1;
    remaining.tv_sec = (time64_t){ -1, 1 };
    restart.poll.tv_sec = remaining.tv_sec;
    if (k3_select_slack(&remaining, false) != MAX_SLACK ||
        restart.poll.tv_sec.low != -1 || restart.poll.tv_sec.high != 1)
        return 2;
    remaining.tv_sec = (time64_t){ -1, 0 };
    if (k3_select_slack(&remaining, false))
        return 3;
    binding.task = &subject;
    subject.stack = &binding;
    subject.files = &files;
    files.fdt = &files.fdtab;
    files.fdtab.open_fds = open_words;
    files.fdtab.max_fds = 81;
    k3_preempt_bind(&binding);
    for (int fd = 0; fd < 81; fd++) {
        int word = fd / 27;
        unsigned long mask = 1UL << (fd % 27);
        unsigned long *set = fd % 3 == 0 ? in : fd % 3 == 1 ? out : ex;

        set[word] = mask;
        if (max_select_fd(fd, &masks) || max_select_fd(fd + 1, &masks) != -EBADF)
            return 4;
        open_words[word] = mask;
        if (max_select_fd(81, &masks) != fd + 1 ||
            max_select_fd(fd + 1, &masks) != fd + 1)
            return 5;
        open_words[word] = 0;
        set[word] = 0;
    }
    in[0] = 1;
    open_words[2] = ex[2] = 1;
    if (max_select_fd(55, &masks) != -EBADF)
        return 6;
    k3_preempt_bind(saved);
    in[0] = 1UL << 26;
    in[1] = 7;
    if (k3_select_validate(28, in) || in[0] != (1UL << 26) || in[1] != 1)
        return 7;
    in[1] = 7;
    if (k3_select_validate(29, in) != -EINVAL)
        return 8;
    in[0] = ULONG_MAX;
    if (k3_select_validate(27, in) != -EINVAL)
        return 9;
    poll.events = mangle_poll(EPOLLIN | EPOLLRDHUP | POLL_BUSY_LOOP);
    if (sizeof(poll) != 5 || demangle_poll(poll.events) != (EPOLLIN | EPOLLRDHUP))
        return 10;
    return 42;
}
