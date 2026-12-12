/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_KSTRTOX_H
#define K3_KSTRTOX_H
#include <asm/types.h>

/* Native numbers and explicit external-format records have distinct APIs. */
#define K3_PARSE_DECL(name, type) \
    int name(const char *s, unsigned int base, type *out) __attribute__((warn_unused_result))
K3_PARSE_DECL(kstrtoull, __k3_u54);
K3_PARSE_DECL(kstrtoll, __k3_s54);
K3_PARSE_DECL(kstrtoul, unsigned long);
K3_PARSE_DECL(kstrtol, long);
K3_PARSE_DECL(kstrtouint, unsigned int);
K3_PARSE_DECL(kstrtoint, int);
K3_PARSE_DECL(kstrtou64, u64);
K3_PARSE_DECL(kstrtos64, s64);
K3_PARSE_DECL(kstrtou32, u32);
K3_PARSE_DECL(kstrtos32, s32);
K3_PARSE_DECL(kstrtou16, u16);
K3_PARSE_DECL(kstrtos16, s16);
K3_PARSE_DECL(kstrtou8, u8);
K3_PARSE_DECL(kstrtos8, s8);
#undef K3_PARSE_DECL
#endif
