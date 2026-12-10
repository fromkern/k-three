/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_STRING_H
#define K3_NATIVE_STRING_H
#include <k3/page.h>
/* Counts and cells are native words. Explicit addresses may include zero.
 * Check namespace spans before mutation; mapping/permission faults still trap.
 * Outputs require nonnull mapped native storage and are preserved on rejection.
 */
k3_word k3t_memset(k3_addr destination, k3_word value, k3_word count);
k3_word k3t_memmove(k3_addr destination, k3_addr source, k3_word count);
k3_word k3t_memcmp(k3_addr first, k3_addr second, k3_word count, k3_word *out);
k3_word k3t_strnlen(k3_addr source, k3_word limit, k3_word *out);
#endif
