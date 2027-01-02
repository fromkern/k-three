/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_UACCESS_H
#define _ASM_K3_UACCESS_H
#ifndef __K3_NATIVE_T27__
#include "host/uaccess.h"
#else
/* Single-executor supervisor ASID-0 copies. Scheduler must explicitly bind the
 * task's user ASID; zero means no user context and fails closed. Word counts.
 * Preflight and temporary supervisor aliases are real; exception-table recovery
 * and concurrent mapping changes are not implemented. */
void k3_uaccess_set_asid(unsigned long asid);
_Bool access_ok(const void *address, unsigned long count);
unsigned long raw_copy_from_user(void *to, const void *from, unsigned long count);
unsigned long raw_copy_to_user(void *to, const void *from, unsigned long count);
unsigned long clear_user(void *to, unsigned long count);
#define __get_user(x, p) ({ \
    __typeof__(p) __p = (p); \
    _Static_assert(sizeof(*__p) == 1, "get_user requires a native scalar cell"); \
    __typeof__(*__p + 0) __value = 0; \
    unsigned long __left = raw_copy_from_user(&__value, __p, 1); \
    (x) = __left ? 0 : __value; __left ? -14 : 0; })
#define __put_user(x, p) ({ \
    __typeof__(p) __p = (p); \
    _Static_assert(sizeof(*__p) == 1, "put_user requires a native scalar cell"); \
    __typeof__(*__p) __value = (x); \
    raw_copy_to_user(__p, &__value, 1) ? -14 : 0; })
#define get_user(x,p) __get_user(x,p)
#define put_user(x,p) __put_user(x,p)
#endif
#endif
