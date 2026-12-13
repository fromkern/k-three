/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_EPOLL_H
#define K3_NATIVE_EPOLL_H

#include <linux/types.h>
#include <uapi/linux/eventpoll.h>
#include <asm/k3_poll.h>

/* A ready-list entry stores a native mask. The user's data is an opaque
 * eight-octet cookie, never a native pointer or a signed integer. */
struct k3_epoll_event {
    __poll_t events;
    __u64 data;
};

static inline bool k3_epoll_import(const struct epoll_event *wire,
                                   struct k3_epoll_event *event)
{
    __poll_t mask;
    int any;

    if (!k3_epoll_decode(&wire->events, &mask) ||
        !k3_wire_any(wire->data.octets, 8, 0, 64, &any))
        return false;
    event->events = mask;
    event->data = wire->data;
    return true;
}

static inline bool k3_epoll_export(__poll_t events, const __u64 *data,
                                   struct epoll_event *wire)
{
    int any;

    if (!k3_wire_any(data->octets, 8, 0, 64, &any) ||
        !k3_epoll_encode(events, &wire->events))
        return false;
    wire->data = *data;
    return true;
}
#endif
