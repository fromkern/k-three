/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_task_flags.h>
#include <asm/irqflags.h>

const struct k3_task_flags k3_pf_fork_clear_mask = { { 2541865835136UL, 0UL } };

const struct k3_task_flags k3_pf_masks[32] = {
    { { 1UL, 0UL } },
    { { 3UL, 0UL } },
    { { 9UL, 0UL } },
    { { 27UL, 0UL } },
    { { 81UL, 0UL } },
    { { 243UL, 0UL } },
    { { 729UL, 0UL } },
    { { 2187UL, 0UL } },
    { { 6561UL, 0UL } },
    { { 19683UL, 0UL } },
    { { 59049UL, 0UL } },
    { { 177147UL, 0UL } },
    { { 531441UL, 0UL } },
    { { 1594323UL, 0UL } },
    { { 4782969UL, 0UL } },
    { { 14348907UL, 0UL } },
    { { 43046721UL, 0UL } },
    { { 129140163UL, 0UL } },
    { { 387420489UL, 0UL } },
    { { 1162261467UL, 0UL } },
    { { 3486784401UL, 0UL } },
    { { 10460353203UL, 0UL } },
    { { 31381059609UL, 0UL } },
    { { 94143178827UL, 0UL } },
    { { 282429536481UL, 0UL } },
    { { 847288609443UL, 0UL } },
    { { 2541865828329UL, 0UL } },
    { { 0UL, 1UL } },
    { { 0UL, 3UL } },
    { { 0UL, 9UL } },
    { { 0UL, 27UL } },
    { { 0UL, 81UL } },
};
const struct k3_task_flags k3_jobctl_trap_mask = { { 4649045868UL,0UL } };
const struct k3_task_flags k3_jobctl_pending_mask = { { 4778186031UL,0UL } };

static int validate(const struct k3_task_flags *flags)
{
    if (flags->words[0] > 3812798742493UL || flags->words[1] > 121UL)
        __builtin_trap();
    int word = 0, weight = 0;
    while (word < 2) {
        int value = flags->words[word], slot = 0;
        int count = word == 0 ? 27 : 5;
        while (slot < count) {
            int next = value >> 1;
            int digit = value - (next << 1);
            if (digit < 0) { digit += 3; next--; }
            if (digit > 1) __builtin_trap();
            weight += digit;
            value = next;
            slot++;
        }
        word++;
    }
    return weight;
}

void k3_task_flags_zero(struct k3_task_flags *out)
{
    unsigned long irq_state = arch_local_irq_save();
    out->words[0] = 0;
    out->words[1] = 0;
    arch_local_irq_restore(irq_state);
}
void k3_task_flags_copy(struct k3_task_flags *out,const struct k3_task_flags *source)
{
    unsigned long irq_state = arch_local_irq_save();
    validate(source);
    unsigned long a = source->words[0], b = source->words[1];
    out->words[0] = a;
    out->words[1] = b;
    arch_local_irq_restore(irq_state);
}
_Bool k3_task_flags_test(const struct k3_task_flags *flags,const struct k3_task_flags *mask)
{
    unsigned long irq_state = arch_local_irq_save();
    validate(flags);
    validate(mask);
    _Bool result = (flags->words[0] & mask->words[0]) != 0 ||
           (flags->words[1] & mask->words[1]) != 0;
    arch_local_irq_restore(irq_state);
    return result;
}
_Bool k3_task_flags_test2(const struct k3_task_flags *flags,const struct k3_task_flags *a,const struct k3_task_flags *b)
{
    unsigned long irq_state = arch_local_irq_save();
    _Bool result = k3_task_flags_test(flags,a) || k3_task_flags_test(flags,b);
    arch_local_irq_restore(irq_state);
    return result;
}
void k3_task_flags_set(struct k3_task_flags *flags,const struct k3_task_flags *mask)
{
    unsigned long irq_state = arch_local_irq_save();
    validate(flags);
    validate(mask);
    flags->words[0] |= mask->words[0];
    flags->words[1] |= mask->words[1];
    arch_local_irq_restore(irq_state);
}
void k3_task_flags_clear(struct k3_task_flags *flags,const struct k3_task_flags *mask)
{
    unsigned long irq_state = arch_local_irq_save();
    validate(flags);
    validate(mask);
    int first = 3812798742493 - (int)mask->words[0];
    int last = 121 - (int)mask->words[1];
    flags->words[0] &= first;
    flags->words[1] &= last;
    arch_local_irq_restore(irq_state);
}
void k3_task_flags_assign(struct k3_task_flags *flags,const struct k3_task_flags *mask,_Bool enabled)
{
    unsigned long irq_state = arch_local_irq_save();
    if (enabled) k3_task_flags_set(flags,mask);
    else k3_task_flags_clear(flags,mask);
    arch_local_irq_restore(irq_state);
}
void k3_task_flags_restore(struct k3_task_flags *flags,const struct k3_task_flags *old,const struct k3_task_flags *mask)
{
    unsigned long irq_state = arch_local_irq_save();
    validate(flags);
    validate(old);
    validate(mask);
    int first = 3812798742493 - (int)mask->words[0];
    int last = 121 - (int)mask->words[1];
    unsigned long a = (flags->words[0] & first) | (old->words[0] & mask->words[0]);
    unsigned long b = (flags->words[1] & last) | (old->words[1] & mask->words[1]);
    flags->words[0] = a;
    flags->words[1] = b;
    arch_local_irq_restore(irq_state);
}
void k3_task_flags_save_set(struct k3_task_flags *flags,const struct k3_task_flags *mask,struct k3_task_flags *added)
{
    unsigned long irq_state = arch_local_irq_save();
    if (flags == added) __builtin_trap();
    validate(flags);
    validate(mask);
    int first = 3812798742493 - (int)flags->words[0];
    int last = 121 - (int)flags->words[1];
    unsigned long a = first & mask->words[0], b = last & mask->words[1];
    k3_task_flags_set(flags,mask);
    added->words[0] = a;
    added->words[1] = b;
    arch_local_irq_restore(irq_state);
}

/* Single-flag scopes keep an opaque one-word 0/1 token. Whole flag-set
 * snapshots always use the explicit two-word out-pointer interfaces above. */
unsigned int k3_task_flag_scope_save(struct k3_task_flags *flags,const struct k3_task_flags *mask)
{
    unsigned long irq_state = arch_local_irq_save();
    if (validate(mask) != 1) __builtin_trap();
    unsigned int added = !k3_task_flags_test(flags,mask);
    k3_task_flags_set(flags,mask);
    unsigned int result = added;
    arch_local_irq_restore(irq_state);
    return result;
}
void k3_task_flag_scope_restore(struct k3_task_flags *flags,const struct k3_task_flags *mask,unsigned int added)
{
    unsigned long irq_state = arch_local_irq_save();
    if (added > 1 || validate(mask) != 1) __builtin_trap();
    validate(flags);
    if (added) k3_task_flags_clear(flags,mask);
    arch_local_irq_restore(irq_state);
}
unsigned long k3_flags_word_clear(unsigned long flags,unsigned long mask)
{
    struct k3_task_flags value,selected;
    value.words[0] = flags; value.words[1] = 0;
    selected.words[0] = mask; selected.words[1] = 0;
    k3_task_flags_clear(&value,&selected);
    return value.words[0];
}
