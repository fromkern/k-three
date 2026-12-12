/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_err.h>

/* Guard cells keep adjacent objects and one-past addresses distinct. No
 * particular virtual address is reserved. Only the kernel's own private
 * object can supply tokens, which must never be dereferenced. */
static const char identities[K3_MAX_ERRNO + 2];

static unsigned long token_index(const void *ptr)
{
    return (unsigned long)ptr - (unsigned long)identities;
}

void *ERR_PTR(long error)
{
    if (!error) return (void *)0;
    if (error > 0 || error < -K3_MAX_ERRNO) __builtin_trap();
    return (void *)&identities[-error];
}

_Bool k3_is_error_pointer(const void *ptr)
{
    unsigned long index = token_index(ptr);
    return ptr && index && index <= K3_MAX_ERRNO;
}

long PTR_ERR(const void *ptr)
{
    if (!ptr) return 0;
    if (!k3_is_error_pointer(ptr)) __builtin_trap();
    return -(long)token_index(ptr);
}

_Bool IS_ERR(const void *ptr)
{
    return k3_is_error_pointer(ptr);
}

_Bool IS_ERR_OR_NULL(const void *ptr)
{
    return !ptr || k3_is_error_pointer(ptr);
}

void *ERR_CAST(const void *ptr)
{
    return (void *)ptr;
}

int PTR_ERR_OR_ZERO(const void *ptr)
{
    if (!k3_is_error_pointer(ptr)) return 0;
    return -(int)token_index(ptr);
}
