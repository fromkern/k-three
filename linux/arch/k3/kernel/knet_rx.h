/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_KNET_RX_H
#define K3_KNET_RX_H
/* RFC 9293 wire sequence space. All local indexes/counts are T27. */
#define SEQ_SPACE 4294967296L
static long advance(long seq, int count)
{
    return (seq + count) % SEQ_SPACE;
}

static long distance(long seq, long base)
{
    long d = seq - base;
    if (d >= SEQ_SPACE / 2)
        d -= SEQ_SPACE;
    if (d < -SEQ_SPACE / 2)
        d += SEQ_SPACE;
    return d;
}

/* Contiguous unread cells hold octets. Beyond them zero marks a gap
 * and 1..256 encode pending octets, preserving the first received copy.
 * Releasing cells advances the right edge without shifting the queue. */
struct knet_rx {
    long next, fin_seq;
    int head, buffered, fin_pending, eof;
    int data[WINDOW];
};

static void knet_rx_queue(struct knet_rx *r, long seq, const int *bytes,
                          int count, int fin)
{
    long offset = distance(seq, r->next);
    long end = offset + count;
    int i, slot, room = WINDOW - r->buffered;
    if (r->eof || offset >= room || end < 0)
        return;
    if (fin && !r->fin_pending && end < room) {
        r->fin_seq = advance(seq, count);
        r->fin_pending = 1;
    }
    for (i = offset < 0 ? -offset : 0; i < count && offset + i < room; i++) {
        slot = (r->head + r->buffered + offset + i) % WINDOW;
        if (!r->data[slot])
            r->data[slot] = bytes[i] + 1;
    }
    while (r->buffered < WINDOW) {
        if (r->fin_pending && r->fin_seq == r->next) {
            r->next = advance(r->next, 1);
            r->eof = 1;
            break;
        }
        slot = (r->head + r->buffered) % WINDOW;
        if (!r->data[slot])
            break;
        r->data[slot]--;
        r->buffered++;
        r->next = advance(r->next, 1);
    }
}

static void knet_rx_consume(struct knet_rx *r, int n)
{
    int i;
    for (i = 0; i < n; i++)
        r->data[(r->head + i) % WINDOW] = 0;
    r->head = (r->head + n) % WINDOW;
    r->buffered -= n;
}
#endif
