/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/binfmts.h>
#include <linux/poll.h>

static struct linux_binprm image;

int k3_exec_ops(void);
int k3_exec_ops(void)
{
    poll_table table;
    __u32 encoded;
    __u16 narrow;
    __poll_t events, decoded;
    unsigned long bits;

    _Static_assert(sizeof(image.buf) == BINPRM_BUF_SIZE);
    _Static_assert(MAX_ARG_STRLEN == 23328);
    image.p = 7625597484986UL;
    image.interp_flags = BINPRM_FLAGS_ENFORCE_NONDUMP | BINPRM_FLAGS_PRESERVE_ARGV0;
    image.have_execfd = true;
    image.execfd_creds = false;
    image.secureexec = true;
    image.point_of_no_return = false;
    image.comm_from_dentry = true;
    image.is_check = false;
    if (!image.have_execfd || image.execfd_creds || !image.secureexec ||
        image.point_of_no_return || !image.comm_from_dentry || image.is_check) return 1;
    image.secureexec = false;
    image.point_of_no_return = true;
    image.execfd_creds = true;
    image.is_check = true;
    if (image.secureexec || !image.point_of_no_return || !image.execfd_creds ||
        !image.have_execfd || !image.is_check || !image.comm_from_dentry) return 2;
    if (image.p != 7625597484986UL || image.interp_flags != 28) return 3;

    init_poll_funcptr(&table, NULL);
    if (poll_requested_events(&table) != poll_requested_events(NULL)) return 4;
    narrow = mangle_poll(poll_requested_events(NULL));
    if (narrow.octets[0] != 255 || narrow.octets[1] != 39) return 5;
    table._key = DEFAULT_POLLMASK | EPOLLRDHUP | EPOLLET | EPOLLONESHOT;
    narrow = mangle_poll(poll_requested_events(&table));
    if (narrow.octets[0] != 69 || narrow.octets[1] != 33) return 6;
    if (demangle_poll(narrow) != (DEFAULT_POLLMASK | EPOLLRDHUP)) return 7;
    events = table._key | EPOLLWAKEUP | EPOLLEXCLUSIVE | EPOLL_URING_WAKE;
    if (!k3_epoll_encode(events, &encoded)) return 8;
    if (!k3_wire_get(encoded.octets, 4, 0, 32, &bits) || bits != 4160758085UL) return 9;
    if (!k3_epoll_decode(&encoded, &decoded) || decoded != events) return 10;
    if (k3_epoll_encode(1U << 16, &encoded) || k3_epoll_encode(2, &encoded)) return 11;
    if (encoded.octets[3] != 248 || encoded.octets[0] != 69) return 12;
    encoded.octets[2] = 1;
    if (k3_epoll_decode(&encoded, &decoded) || decoded != events) return 13;
    encoded.octets[2] = 256;
    return k3_epoll_decode(&encoded, &decoded) || decoded != events;
}
