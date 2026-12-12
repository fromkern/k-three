/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_XARRAY_H
#define K3_XARRAY_H
#include <asm/k3_err.h>

/* A slot remains a single, atomically publishable cell. Aligned pointers
 * use residue 0 mod 9. Value entries use 1 mod 3, including user tags
 * 1 and 3 (encoded as residues 1 and 4). Internal numbers use 2 mod 9,
 * nodes use 5 mod 9, so high-address nodes cannot alias negative errno.
 * Allocation must provide nine-cell alignment for stored pointers. */
#define K3_XA_ALIGN 9UL
#define K3_XA_VALUES 2541865828329UL
#define K3_XA_INTERNALS 847288609443UL
static inline void *k3_xa_value(unsigned long value)
{
    if (value >= K3_XA_VALUES) __builtin_trap();
    return (void *)(value * 3UL + 1UL);
}

static inline void *k3_xa_tag(void *p, unsigned long tag)
{
    if ((unsigned long)p % K3_XA_ALIGN || (tag && tag != 1 && tag != 3))
        __builtin_trap();
    return (void *)((unsigned long)p + (tag == 3 ? 4UL : tag));
}

static inline unsigned int k3_xa_tag_of(const void *p)
{
    unsigned int tag = (unsigned long)p % K3_XA_ALIGN;
    return tag == 4 ? 3 : tag;
}

static inline void *k3_xa_internal(unsigned long value)
{
    if (value >= K3_XA_INTERNALS - K3_MAX_ERRNO &&
        value < (unsigned long)-K3_MAX_ERRNO) __builtin_trap();
    return (void *)(value * K3_XA_ALIGN + 2UL);
}

static inline _Bool k3_xa_error(const void *entry)
{
    unsigned long n = (unsigned long)entry;
    return n % K3_XA_ALIGN == 2 && n / K3_XA_ALIGN >= K3_XA_INTERNALS - K3_MAX_ERRNO;
}

static inline int k3_xa_errno(const void *entry)
{
    if (!k3_xa_error(entry)) return 0;
    return -(int)(K3_XA_INTERNALS - (unsigned long)entry / K3_XA_ALIGN);
}

static inline void *k3_xa_node(const void *p)
{
    if (!p || (unsigned long)p % K3_XA_ALIGN) __builtin_trap();
    return (void *)((unsigned long)p + 5UL);
}
#endif
