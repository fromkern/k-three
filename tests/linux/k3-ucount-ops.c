/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/rcuref.h>
#include <linux/hash.h>

int k3_ucount_ops(void);
int k3_ucount_ops(void)
{
    rcuref_t ref;
    atomic_long_t count;
    unsigned int expected;

    atomic_long_set(&count, 1);
    if (atomic_long_dec_if_positive(&count) != 0 || atomic_long_read(&count))
        return 1;
    if (atomic_long_dec_if_positive(&count) != -1 || atomic_long_read(&count))
        return 2;
    atomic_long_set(&count, -7);
    if (atomic_long_dec_if_positive(&count) != -8 || atomic_long_read(&count) != -7)
        return 3;
    atomic_long_set(&count, LONG_MIN);
    if (atomic_long_dec_if_positive(&count) != LONG_MAX || atomic_long_read(&count) != LONG_MIN)
        return 4;

    rcuref_init(&ref, 1);
    if (rcuref_read(&ref) != 1 || rcuref_is_dead(&ref))
        return 5;
    expected = atomic_sub_return_release(1, &ref.refcnt);
    if (expected != RCUREF_NOREF || rcuref_read(&ref) || rcuref_is_dead(&ref))
        return 6;
    if (!atomic_try_cmpxchg_release(&ref.refcnt, &expected, RCUREF_DEAD) ||
        !rcuref_is_dead(&ref) || rcuref_read(&ref))
        return 7;
    atomic_set(&ref.refcnt, RCUREF_RELEASED);
    if (!rcuref_is_dead(&ref) || rcuref_read(&ref))
        return 8;
    atomic_set(&ref.refcnt, RCUREF_MAXREF);
    if (!atomic_add_negative_relaxed(1, &ref.refcnt) || rcuref_is_dead(&ref))
        return 9;
    atomic_set(&ref.refcnt, RCUREF_SATURATED);
    if (rcuref_is_dead(&ref) || rcuref_read(&ref) != RCUREF_SATURATED + 1)
        return 10;
    if (hash_long(ULONG_MAX, 7) >= 2187 || hash_long(LONG_MIN, 7) >= 2187)
        return 11;
    return 0;
}

int main(void);
int main(void)
{
    int result = k3_ucount_ops();
    return result ? -result : 42;
}
