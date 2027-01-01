/* SPDX-License-Identifier: EUPL-1.2 */
/* Exercise the actual T27 receive queue with a small window to force wrap. */
#define WINDOW 7
#include "../../linux/arch/k3/kernel/knet_rx.h"

int check_tcp(void)
{
    struct knet_rx r;
    int x[7], i;
    r.head = 0;
    r.buffered = 0;
    r.next = SEQ_SPACE - 2;
    r.eof = 0;
    r.fin_pending = 0;
    for (i = 0; i < WINDOW; i++) {
        r.data[i] = 0;
        x[i] = i;
    }
    x[3] = 255;
    if (distance(2, r.next) != 4 || distance(r.next, 2) != -4)
        return 1;
    knet_rx_queue(&r, 0, x + 2, 3, 0);
    knet_rx_queue(&r, 1, x, 2, 0);
    if (r.buffered || r.eof || r.next != SEQ_SPACE - 2)
        return 2;
    knet_rx_queue(&r, r.next, x, 3, 0);
    if (r.next != 3 || r.buffered != 5)
        return 3;
    for (i = 0; i < 5; i++)
        if (r.data[i] != x[i])
            return 4;
    knet_rx_consume(&r, 4);
    knet_rx_queue(&r, 2, x, 7, 1);
    if (r.next != 9 || r.buffered != WINDOW || r.eof)
        return 5;
    for (i = 1; i <= 6; i++)
        if (r.data[(r.head + i) % WINDOW] != x[i])
            return 6;
    knet_rx_consume(&r, 7);
    knet_rx_queue(&r, 11, x + 2, 2, 1);
    if (r.buffered || r.eof || r.next != 9)
        return 7;
    knet_rx_queue(&r, 9, x, 2, 0);
    if (!r.eof || r.next != 14 || r.buffered != 4)
        return 8;
    knet_rx_queue(&r, 13, x, 1, 1);
    if (r.next != 14 || r.buffered != 4)
        return 9;
    return 0;
}
