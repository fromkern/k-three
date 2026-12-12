/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_ERR_H
#define K3_ERR_H
#define K3_MAX_ERRNO 4095
/* Pointer results use object identity. Integer syscall results retain the
 * negative errno convention. Classify before an explicit pointer-to-word
 * cast loses the distinction. The predicate does not evaluate its operand. */
#define IS_ERR_VALUE(x) (__builtin_k3_pointer_p(x) ? \
                         k3_is_error_pointer((const void *)(x)) : \
                         ((unsigned long)(x) >= (unsigned long)-K3_MAX_ERRNO))
_Bool k3_is_error_pointer(const void *ptr);
void *ERR_PTR(long error) __attribute__((warn_unused_result));
long PTR_ERR(const void *ptr) __attribute__((warn_unused_result));
_Bool IS_ERR(const void *ptr) __attribute__((warn_unused_result));
_Bool IS_ERR_OR_NULL(const void *ptr) __attribute__((warn_unused_result));
void *ERR_CAST(const void *ptr) __attribute__((warn_unused_result));
int PTR_ERR_OR_ZERO(const void *ptr) __attribute__((warn_unused_result));
#define ERR_PTR_PCPU(error) ((void __percpu *)ERR_PTR(error))
#define IOMEM_ERR_PTR(error) ((void __iomem *)ERR_PTR(error))
#define PTR_ERR_PCPU(ptr) PTR_ERR((const void *)(ptr))
#define IS_ERR_PCPU(ptr) IS_ERR((const void *)(ptr))
#endif
