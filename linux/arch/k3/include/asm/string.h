/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/string.h
 *
 * Architecture-optimized string and memory primitives for K-Three Linux.
 */

#ifndef _ASM_K3_STRING_H
#define _ASM_K3_STRING_H

#define __HAVE_ARCH_MEMSET
#define __HAVE_ARCH_MEMCPY
#define __HAVE_ARCH_STRLEN

static inline void *memset(void *s, int c, size_t count)
{
    char *xs = (char *)s;
    while (count--) {
        *xs++ = (char)c;
    }
    return s;
}

#ifdef __K3_NATIVE_T27__
/* Search full cells. Narrowing each load to a tryte would misidentify
 * nonzero high trits as zero in copy_struct_to_user padding checks. */
#define __HAVE_ARCH_MEMCHR
#define __HAVE_ARCH_MEMCHR_INV
static inline void *k3_search_cells(const void *start, int c, size_t n, _Bool inverse)
{
    const int *cell = start;
    int needle = (char)c;
    if (n && (unsigned long)start > 7625597484986UL - (n - 1))
        __builtin_trap();
    while (n) {
        if ((*cell == needle) != inverse)
            return (void *)cell;
        if (--n)
            ++cell;
    }
    return (void *)0;
}

static inline void *memchr(const void *s, int c, size_t n)
{
    return k3_search_cells(s, c, n, 0);
}

static inline void *memchr_inv(const void *s, int c, size_t n)
{
    return k3_search_cells(s, c, n, 1);
}

#define __HAVE_ARCH_STRNCMP
static inline int strncmp(const char *a, const char *b, size_t n)
{
    while (n--) {
        unsigned char x = *a++, y = *b++;
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            break;
    }
    return 0;
}

#define __HAVE_ARCH_MEMMOVE
/* A T27 object occupies whole cells. A tryte lvalue would narrow pointers
 * and aggregate fields. Reject wrapped spans before the first store. */
static inline void *memmove(void *dest, const void *src, size_t count)
{
    unsigned long *d = dest;
    const unsigned long *s = src;
    if (!count)
        return dest;
    if ((unsigned long)d > 7625597484986UL - (count - 1) ||
        (unsigned long)s > 7625597484986UL - (count - 1))
        __builtin_trap();
    if ((unsigned long)d > (unsigned long)s) {
        while (count) {
            --count;
            d[count] = s[count];
        }
    } else {
        for (size_t i = 0; i < count; ++i)
            d[i] = s[i];
    }
    return dest;
}

static inline void *memcpy(void *dest, const void *src, size_t count)
{
    return memmove(dest, src, count);
}
#else
static inline void *memcpy(void *dest, const void *src, size_t count)
{
    char *tmp = (char *)dest;
    const char *s = (const char *)src;
    while (count--) {
        *tmp++ = *s++;
    }
    return dest;
}

#endif

static inline size_t strlen(const char *s)
{
    const char *sc = s;
    while (*sc != '\0') {
        sc++;
    }
    return (size_t)(sc - s);
}

#endif /* _ASM_K3_STRING_H */
