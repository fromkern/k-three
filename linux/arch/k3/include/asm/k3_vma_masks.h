/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_VMA_MASKS_H
#define K3_NATIVE_VMA_MASKS_H
#include <asm/k3_vm_flags.h>

#if defined(CONFIG_MMU) || defined(CONFIG_STACK_GROWSUP) || defined(CONFIG_ARCH_HAS_PKEYS)
#error VMA masks require the T27 NOMMU downward stack profile
#endif

#define VM_NONE k3_vm_none()
#define VM_READ k3_vm_bit(0)
#define VM_WRITE k3_vm_bit(1)
#define VM_EXEC k3_vm_bit(2)
#define VM_SHARED k3_vm_bit(3)
#define VM_MAYREAD k3_vm_bit(4)
#define VM_MAYWRITE k3_vm_bit(5)
#define VM_MAYEXEC k3_vm_bit(6)
#define VM_MAYSHARE k3_vm_bit(7)
#define VM_GROWSDOWN k3_vm_bit(8)
#define VM_MAYOVERLAY k3_vm_bit(9)
#define VM_PFNMAP k3_vm_bit(10)
#define VM_MAYBE_GUARD k3_vm_bit(11)
#define VM_UFFD_WP k3_vm_bit(12)
#define VM_LOCKED k3_vm_bit(13)
#define VM_IO k3_vm_bit(14)
#define VM_SEQ_READ k3_vm_bit(15)
#define VM_RAND_READ k3_vm_bit(16)
#define VM_DONTCOPY k3_vm_bit(17)
#define VM_DONTEXPAND k3_vm_bit(18)
#define VM_LOCKONFAULT k3_vm_bit(19)
#define VM_ACCOUNT k3_vm_bit(20)
#define VM_NORESERVE k3_vm_bit(21)
#define VM_HUGETLB k3_vm_bit(22)
#define VM_SYNC k3_vm_bit(23)
#define VM_ARCH_1 k3_vm_bit(24)
#define VM_MAPPED_COPY VM_ARCH_1
#define VM_WIPEONFORK k3_vm_bit(25)
#define VM_DONTDUMP k3_vm_bit(26)
#ifdef CONFIG_MEM_SOFT_DIRTY
#define VM_SOFTDIRTY k3_vm_bit(27)
#else
#define VM_SOFTDIRTY VM_NONE
#endif
#define VM_MIXEDMAP k3_vm_bit(28)
#define VM_HUGEPAGE k3_vm_bit(29)
#define VM_NOHUGEPAGE k3_vm_bit(30)
#define VM_MERGEABLE k3_vm_bit(31)

#define VM_UFFD_MISSING VM_NONE
#define VM_UFFD_MINOR VM_NONE
#define VM_SHADOW_STACK VM_NONE
#define VM_GROWSUP VM_NONE
#define VM_MTE VM_NONE
#define VM_MTE_ALLOWED VM_NONE
#define VM_ALLOW_ANY_UNCACHED VM_NONE
#define VM_DROPPABLE VM_NONE
#define VM_SEALED VM_NONE
#define VM_STACK_EARLY VM_NONE
#define VM_STACK_INCOMPLETE_SETUP k3_vm_join(VM_RAND_READ, VM_SEQ_READ)
#define VM_ACCESS_FLAGS k3_vm_join(k3_vm_join(VM_READ, VM_WRITE), VM_EXEC)
#define VM_DATA_FLAGS_NON_EXEC k3_vm_join(k3_vm_join(VM_READ, VM_WRITE), \
    k3_vm_join(k3_vm_join(VM_MAYREAD, VM_MAYWRITE), VM_MAYEXEC))
#define VM_DATA_FLAGS_EXEC k3_vm_join(VM_DATA_FLAGS_NON_EXEC, VM_EXEC)
/* The personality syscall exposes a numeric flag value. */
static inline vm_flags_t k3_vm_task_exec(unsigned long personality, unsigned long selector)
{
    if ((personality / selector) % 2)
        return VM_EXEC;
    return VM_NONE;
}
#define TASK_EXEC k3_vm_task_exec(current->personality, READ_IMPLIES_EXEC)
#define VM_DATA_FLAGS_TSK_EXEC k3_vm_join(VM_DATA_FLAGS_NON_EXEC, TASK_EXEC)
#ifndef VM_DATA_DEFAULT_FLAGS
#define VM_DATA_DEFAULT_FLAGS VM_DATA_FLAGS_EXEC
#endif
#define VM_STACK_DEFAULT_FLAGS VM_DATA_DEFAULT_FLAGS
#define VM_STARTGAP_FLAGS VM_GROWSDOWN
#define VM_STACK VM_GROWSDOWN
#define VM_STACK_FLAGS k3_vm_join(k3_vm_join(VM_STACK, VM_STACK_DEFAULT_FLAGS), VM_ACCOUNT)
#define VM_SPECIAL k3_vm_join(k3_vm_join(VM_IO, VM_DONTEXPAND), k3_vm_join(VM_PFNMAP, VM_MIXEDMAP))
#define VM_NO_KHUGEPAGED k3_vm_join(VM_SPECIAL, VM_HUGETLB)
#define VM_INIT_DEF_MASK VM_NOHUGEPAGE
#define VM_LOCKED_MASK k3_vm_join(VM_LOCKED, VM_LOCKONFAULT)
#define VM_ATOMIC_SET_ALLOWED VM_MAYBE_GUARD
#define VM_ARCH_CLEAR VM_NONE
#define VM_FLAGS_CLEAR VM_NONE
#define VM_STICKY k3_vm_join(VM_SOFTDIRTY, VM_MAYBE_GUARD)
#define VM_IGNORE_MERGE VM_STICKY
#define VM_COPY_ON_FORK k3_vm_join(k3_vm_join(VM_PFNMAP, VM_MIXEDMAP), \
    k3_vm_join(VM_UFFD_WP, VM_MAYBE_GUARD))
#endif
