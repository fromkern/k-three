/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_CONTEXT_H
#define K3_CONTEXT_H
#include <asm/mmu.h>

#ifdef CONFIG_K3_INITRAMFS
struct mm_struct;
int k3_copy_image(struct mm_struct *mm, const struct mm_struct *old);
void k3_free_image(struct k3_user_image *image);
#endif
int k3_mm_create(mm_context_t *ctx);
_Bool k3_mm_drop(mm_context_t *ctx);
void k3_mm_bind(const mm_context_t *ctx);
void k3_mm_detach(const mm_context_t *ctx);
void k3_uaccess_revoke(unsigned long asid);
#endif
