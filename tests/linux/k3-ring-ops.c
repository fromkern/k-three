/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/kernel.h>
#include <linux/irqflags.h>
#include <linux/string.h>
#include "../../../kernel/printk/printk_ringbuffer.h"
#include "../../../kernel/printk/internal.h"

int k3_ring_ops(void);
int k3_ring_ops(void)
{
    struct printk_record record;
    struct printk_info info;
    char text[9];
    prb_seq_t initial = PRB_INITIAL_SEQ(5);
    prb_seq_t zero = PRB_ZERO_SEQ;
    prb_seq_t last = { 7625597484986UL, 13 };
    prb_seq_t next = prb_seq_add(last, 1);
    if (next.low || next.high != 14 || !prb_seq_lt(last, next)) return 1;
    if (!prb_seq_zero(prb_seq_add(initial, _DESCS_COUNT(5)))) return 2;
    if (!prb_seq_eq(k3_prb_expand(last, 0), next)) return 3;
    if (!prb_seq_eq(k3_prb_expand(next, last.low), last)) return 4;
    prb_seq_t lower = k3_prb_expand(zero, 3812798742493UL);
    prb_seq_t upper = k3_prb_expand(zero, 3812798742494UL);
    if (lower.high || upper.high != 7625597484986UL) return 5;
    if (lower.low != 3812798742493UL || upper.low != 3812798742494UL) return 6;
    prb_rec_init_wr(&record, 9);
    if (record.info || record.text_buf || record.text_buf_size != 9) return 7;
    prb_rec_init_rd(&record, &info, text, 9);
    if (record.info != &info || record.text_buf != text || record.text_buf_size != 9) return 8;
    record.info->seq = next;
    record.info->ts_nsec = last;
    record.info->caller_id = 4294967295UL;
    record.info->flags = LOG_NEWLINE | LOG_CONT;
    record.info->level = 7;
    if (!prb_seq_eq(info.seq, next) || !prb_seq_eq(info.ts_nsec, last)) return 9;
    if (info.caller_id != 4294967295UL || info.level != 7) return 10;
    if ((info.flags & LOG_FORCE_CON) || !(info.flags & LOG_NEWLINE) || !(info.flags & LOG_CONT)) return 11;
    return 0;
}
