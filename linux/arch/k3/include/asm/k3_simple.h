/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SIMPLE_H
#define K3_SIMPLE_H
#include <linux/types.h>

__k3_u54 k3_simple_strntoull(const char *s, char **end, unsigned int base, size_t limit);
__k3_s54 k3_simple_strntoll(const char *s, char **end, unsigned int base, size_t limit);
#endif
