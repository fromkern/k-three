/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/string.h>
#include <linux/irq.h>
#include <linux/console.h>
#include "../../../kernel/printk/printk_ringbuffer.h"

int k3_nbcon_ops(void);
int k3_nbcon_ops(void)
{
    atomic_t owner;
    k3_atomic_set(&owner, 0);
    struct nbcon_state cur = {};
    unsigned long saved = arch_local_irq_save();
    for (unsigned int p = 0; p < NBCON_PRIO_MAX; ++p)
        for (unsigned int req = 0; req < NBCON_PRIO_MAX; ++req)
            for (unsigned int flags = 0; flags < 4; ++flags) {
                struct nbcon_state next = { p, req, flags % 2, flags / 2, 0 };
                int word = p + 9 * req + 81 * (flags % 2) + 243 * (flags / 2);
                if (!k3_nbcon_exchange(&owner, &cur, &next) || k3_atomic_read(&owner) != word)
                    return 1;
                cur = next;
                cur.unsafe = !next.unsafe;
                if (k3_nbcon_exchange(&owner, &cur, &next) || cur.cpu ||
                    cur.prio != p || cur.req_prio != req || cur.unsafe != next.unsafe ||
                    cur.unsafe_takeover != next.unsafe_takeover || !arch_irqs_disabled())
                    return 2;
            }
    arch_local_irq_restore(saved);
    prb_seq_t low = { 7625597484986UL, 3 };
    prb_seq_t high = { 0, 4 };
    if (!prb_seq_eq(prb_seq_prev(high), low) ||
        !prb_seq_eq(prb_seq_add_distance(low, high, low), high) ||
        !prb_seq_eq(prb_seq_prev(prb_seq_word(0)), PRB_SEQ_MAX))
        return 3;
    return 0;
}
