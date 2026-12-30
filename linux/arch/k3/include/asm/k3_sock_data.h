/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SOCK_DATA_H
#define K3_SOCK_DATA_H

#include <linux/rcupdate.h>
#include <asm/irqflags.h>

#ifdef CONFIG_SMP
#error "K3 socket data requires a single executor"
#endif

#define SK_USER_DATA_NOCOPY 1UL
#define SK_USER_DATA_BPF    3UL
#define SK_USER_DATA_PSOCK  9UL

/* Local IRQ exclusion makes the pair indivisible on K3. RCU still orders
 * publication of the pointee and protects its lifetime. The callback lock
 * remains the writer lock. No low address trits are reserved. */
struct k3_sock_data {
    void __rcu *pointer;
    unsigned long flags;
};

static inline bool k3_sock_flags_valid(unsigned long flags)
{
    return flags < 27 && flags % 3 < 2 &&
           flags / 3 % 3 < 2 && flags / 9 < 2;
}

static inline void k3_sock_publish(struct k3_sock_data *data, void *ptr,
                                   unsigned long flags)
{
    unsigned long irq = arch_local_irq_save();

    WRITE_ONCE(data->flags, flags);
    rcu_assign_pointer(data->pointer, ptr);
    arch_local_irq_restore(irq);
}

/* Keep the lockdep predicate in the caller's context. */
#define k3_sock_dereference(data, required, locked) ({                       \
    const struct k3_sock_data *sd__ = (data);                               \
    unsigned long want__ = (required);                                      \
    unsigned long irq__ = arch_local_irq_save();                            \
    void *ptr__ = rcu_dereference_check(sd__->pointer, (locked));           \
    unsigned long flags__ = READ_ONCE(sd__->flags);                         \
    arch_local_irq_restore(irq__);                                          \
    (flags__ & want__) == want__ ? ptr__ : NULL;                            \
})

/* The destination socket has not been published yet. Observe the parent's
 * pair once, without dereferencing the pointed-to data. */
static inline void k3_sock_clone_data(struct k3_sock_data *dst,
                                      const struct k3_sock_data *src)
{
    unsigned long irq = arch_local_irq_save();
    unsigned long flags = READ_ONCE(src->flags);
    void *ptr = rcu_access_pointer(src->pointer);

    arch_local_irq_restore(irq);
    if (flags & SK_USER_DATA_NOCOPY) {
        flags = 0;
        ptr = NULL;
    }
    dst->flags = flags;
    RCU_INIT_POINTER(dst->pointer, ptr);
}
#endif
