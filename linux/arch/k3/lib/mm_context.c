/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_context.h>
#include <asm/irqflags.h>
#include <asm/uaccess.h>
#include <linux/errno.h>
#include <k3/control.h>

/* Reference MMIO v1. CREATE rejects duplicate spaces and allocation
 * failures identically. Never adopt a rejected identifier or spin on OOM.
 * Serialize the cursor and all staged MMIO transactions on the UP target. */
enum { ASID_REG = 1, CURRENT_ASID_REG = 21, CREATE_SPACE = 4, DROP_SPACE = 6 };
static unsigned long next_asid = 1;

static inline _Bool owns_space(const mm_context_t *ctx)
{
    return ctx && ctx->owner == ctx && ctx->root.asid && ctx->root.asid < 4294967295UL;
}

int k3_mm_create(mm_context_t *ctx)
{
    unsigned long flags = arch_local_irq_save();
    int result = -EINVAL;
    if (ctx && ctx->owner != ctx && !k3t_read(CURRENT_ASID_REG)) {
        unsigned long id = next_asid;
        next_asid = id == 4294967294UL ? 1 : id + 1;
        result = -ENOMEM;
        if (!k3t_write(ASID_REG, id) && k3t_command(CREATE_SPACE)) {
            ctx->root.asid = id;
            ctx->owner = ctx;
#ifdef CONFIG_K3_INITRAMFS
            ctx->image = 0;
#endif
            result = 0;
        }
    }
    arch_local_irq_restore(flags);
    return result;
}

_Bool k3_mm_drop(mm_context_t *ctx)
{
    unsigned long flags = arch_local_irq_save();
    _Bool removed = 0;
    /* The device refuses current and saved trap ASIDs. Leave ownership
     * intact on rejection. Linux destroy_context cannot return an error. */
    if (owns_space(ctx) && !k3t_read(CURRENT_ASID_REG) &&
        !k3t_write(ASID_REG, ctx->root.asid) && k3t_command(DROP_SPACE)) {
        k3_uaccess_revoke(ctx->root.asid);
        ctx->root.asid = 0;
        ctx->owner = 0;
        removed = 1;
    }
    arch_local_irq_restore(flags);
#ifdef CONFIG_K3_INITRAMFS
    if (removed) {
        k3_free_image(ctx->image);
        ctx->image = 0;
    }
#endif
    return removed;
}

void k3_mm_bind(const mm_context_t *ctx)
{
    unsigned long flags = arch_local_irq_save();
    if (!owns_space(ctx) || k3t_read(CURRENT_ASID_REG))
        __builtin_trap();
    k3_uaccess_set_asid(ctx->root.asid);
    arch_local_irq_restore(flags);
}

void k3_mm_detach(const mm_context_t *ctx)
{
    unsigned long flags = arch_local_irq_save();
    if (!owns_space(ctx))
        __builtin_trap();
    k3_uaccess_revoke(ctx->root.asid);
    arch_local_irq_restore(flags);
}
