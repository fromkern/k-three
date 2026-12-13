/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_UACCESS_H
#define K3_NATIVE_UACCESS_H
#include <k3/control.h>
#include <k3/string.h>
#define K3_NATIVE_UACCESS_WINDOW 129140163
/* ASID-0 supervisor, serialized MMU/staging access, reserved unmapped window.
 * Counts are native words; return uncopied words, or -1 for negative counts /
 * internal cleanup failure. Buffers must not overlap physically. Permission /
 * namespace rejection is preflighted; allocation/change faults may still trap.
 */
k3_word k3t_copy_from_user(k3_addr destination, k3_word asid, k3_addr source, k3_word count);
k3_word k3t_copy_to_user(k3_word asid, k3_addr destination, k3_addr source, k3_word count);
k3_word k3t_clear_user(k3_word asid, k3_addr destination, k3_word count);
#endif
