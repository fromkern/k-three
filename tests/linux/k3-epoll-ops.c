/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/poll.h>
#include <linux/eventpoll.h>
#include <k3/control.h>

int k3_epoll_ops(void);
int k3_epoll_ops(void)
{
    struct epoll_event in = { 0 }, out = { 0 };
    struct k3_epoll_event local;
    struct epoll_event *user = (struct epoll_event *)65610;

    _Static_assert(sizeof(in) == 12);
    in.events.octets[0] = 9;
    in.events.octets[3] = 192;
    in.data.octets[7] = 255;
    in.data.octets[0] = 42;
    if (!k3_epoll_import(&in, &local) ||
        local.events != (EPOLLIN | EPOLLERR | EPOLLET | EPOLLONESHOT) ||
        local.data.octets[7] != 255 || local.data.octets[0] != 42)
        return 1;
    if (!k3_epoll_export(EPOLLIN | EPOLLERR, &local.data, &out) ||
        out.events.octets[0] != 9 || out.events.octets[3] ||
        out.data.octets[0] != 42 || out.data.octets[7] != 255)
        return 2;
    in.events.octets[0] = 0;
    in.data.octets[1] = 256;
    if (k3_epoll_import(&in, &local) ||
        local.events != (EPOLLIN | EPOLLERR | EPOLLET | EPOLLONESHOT) ||
        local.data.octets[1] != 0)
        return 3;
    if (k3_epoll_export(EPOLLHUP, &in.data, &out) ||
        out.events.octets[0] != 9 || out.data.octets[1] != 0)
        return 4;
    in.data.octets[1] = 0;
    in.events.octets[2] = 1;
    if (k3_epoll_import(&in, &local))
        return 5;
    if (k3_epoll_export(2, &local.data, &out) || out.events.octets[0] != 9)
        return 6;
    /* With no ASID bound, a valid event must still fail user access. */
    if (epoll_put_uevent(EPOLLIN, local.data, user))
        return 7;
    if (k3t_write(1, 1) != 0 || !k3t_command(4) ||
        !k3t_map(1, (int)user, 4790259, 11))
        return 8;
    k3_uaccess_set_asid(1);
    if (epoll_put_uevent(EPOLLHUP, local.data, user) != user + 1 ||
        __copy_from_user(&in, user, sizeof(in)) ||
        !k3_epoll_import(&in, &local) || local.events != EPOLLHUP ||
        local.data.octets[0] != 42 || local.data.octets[7] != 255)
        return 9;
    k3_uaccess_set_asid(0);
    if (!k3t_unmap(1, (int)user))
        return 10;
    /* Unmapping leaves the address space allocated. Drop it as well. */
    if (k3t_write(1, 1) || !k3t_command(6))
        return 11;
    return 0;
}
