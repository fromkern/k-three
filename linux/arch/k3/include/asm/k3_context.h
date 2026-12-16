/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_CONTEXT_H
#define K3_CONTEXT_H
#include <asm/mmu.h>

int k3_mm_create(mm_context_t *ctx);
_Bool k3_mm_drop(mm_context_t *ctx);
void k3_mm_bind(const mm_context_t *ctx);
void k3_mm_detach(const mm_context_t *ctx);
void k3_uaccess_revoke(unsigned long asid);
#endif
