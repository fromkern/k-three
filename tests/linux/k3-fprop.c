// SPDX-License-Identifier: GPL-2.0
#include <linux/flex_proportions.h>
#include <linux/limits.h>

static struct fprop_global total;
static struct fprop_local_percpu a, b;

static bool fraction(unsigned long nl, unsigned long nh,
		     unsigned long dl, unsigned long dh)
{
	__k3_u54 num, den;

	fprop_fraction_percpu(&total, &a, &num, &den);
	return num.low == nl && num.high == nh && den.low == dl && den.high == dh;
}

int main(void)
{
	unsigned long irq = arch_local_irq_save();
	__k3_s54 largest = { LONG_MAX, LONG_MAX };
	int initial = preempt_count();

	if (fprop_global_init(&total, GFP_KERNEL) ||
	    fprop_local_init_percpu(&a, GFP_KERNEL) ||
	    fprop_local_init_percpu(&b, GFP_KERNEL))
		return 1;
	if (fprop_new_period(&total, 1) || !fraction(0, 0, 1, 0))
		return 2;
	__fprop_add_percpu(&total, &a, 9);
	__fprop_add_percpu_max(&total, &b, FPROP_FRAC_BASE, 10);
	if (!fraction(9, 0, 20, 0) || !fprop_new_period(&total, 1) ||
	    a.period || !fraction(4, 0, 10, 0))
		return 3;
	if (!fprop_new_period(&total, 2) || !fraction(1, 0, 2, 0))
		return 4;

	/* ceil((den - 3*num) / 2) = 4, crossing both natural low limbs. */
	percpu_counter_set(&a.events, (__k3_s54){ -3, 1 });
	percpu_counter_set(&total.events, (__k3_s54){ -2, 3 });
	__fprop_add_percpu_max(&total, &a, FPROP_FRAC_BASE / 3, 10);
	if (!fraction(1, 1, 2, 3))
		return 5;
	__fprop_add_percpu_max(&total, &a, FPROP_FRAC_BASE / 3, 10);
	__fprop_add_percpu_max(&total, &a, 0, 50);
	if (!fraction(1, 1, 2, 3))
		return 6;

	percpu_counter_set(&a.events, (__k3_s54){ });
	percpu_counter_set(&total.events, largest);
	/* The mathematical cap exceeds the entire T54 domain. */
	if (!fprop_new_period(&total, 1))
		return 7;
	__fprop_add_percpu_max(&total, &a, FPROP_FRAC_BASE - 1, 31);
	if (!fraction(31, 0, 5719198113771UL, 1906399371246UL))
		return 8;

	total.period = a.period = UINT_MAX;
	percpu_counter_set(&a.events, largest);
	percpu_counter_set(&total.events, largest);
	if (!fprop_new_period(&total, 40) || total.period != 39 ||
	    !fraction(3566646401916UL, 3, 3566646401916UL, 3))
		return 9;
	if (!fprop_new_period(&total, 44) || !fraction(1, 0, 1, 0))
		return 10;
	percpu_counter_set(&a.events, largest);
	percpu_counter_set(&total.events, largest);
	if (!fprop_new_period(&total, 85) || !fraction(0, 0, 1, 0))
		return 11;
	fprop_local_destroy_percpu(&a);
	fprop_local_destroy_percpu(&b);
	fprop_global_destroy(&total);
	if (!arch_irqs_disabled() || preempt_count() != initial)
		return 12;
	arch_local_irq_restore(irq);
	return 42;
}
