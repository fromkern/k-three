/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_TASK_FLAGS_H
#define K3_NATIVE_TASK_FLAGS_H
#if !defined(__K3_NATIVE_T27__)
#error Task flags require the native T27 profile
#endif
#ifdef CONFIG_SMP
#error Native task-flag snapshots require an SMP implementation
#endif
/* Preserve all 32 Linux positions, including reserved holes. Each cell holds
 * 27 Boolean trits; the second cell uses five. No aggregate value ABI is used.
 * Task flags retain owner/ptrace/fork serialization. Reads and compound writes
 * additionally save/restore IRQ state so UP observers cannot see torn cells.
 * This is not an NMI-safe or SMP atomic implementation. */
struct k3_task_flags { unsigned long words[2]; };
struct k3_jobctl { struct k3_task_flags flags; unsigned int stop_signal; };
extern const struct k3_task_flags k3_pf_masks[32];
extern const struct k3_task_flags k3_pf_fork_clear_mask;
/* Constant-only initializer; reject positions outside the 32-place record. */
#define K3_TASK_FLAG_INIT(bit) { .words = { \
    ((bit)<27 ? (1UL<<(bit)) : 0UL) + 0UL*sizeof(char[((bit)>=0 && (bit)<32)?1:-1]), \
    ((bit)>=27 ? (1UL<<((bit)-27)) : 0UL) } }
extern const struct k3_task_flags k3_jobctl_trap_mask,k3_jobctl_pending_mask;
unsigned int k3_task_flag_scope_save(struct k3_task_flags *flags,const struct k3_task_flags *mask);
void k3_task_flag_scope_restore(struct k3_task_flags *flags,const struct k3_task_flags *mask,unsigned int added);
unsigned long k3_flags_word_clear(unsigned long flags,unsigned long mask);
void k3_task_flags_zero(struct k3_task_flags *out);
void k3_task_flags_copy(struct k3_task_flags *out,const struct k3_task_flags *source);
_Bool k3_task_flags_test(const struct k3_task_flags *flags,const struct k3_task_flags *mask);
_Bool k3_task_flags_test2(const struct k3_task_flags *flags,const struct k3_task_flags *a,const struct k3_task_flags *b);
void k3_task_flags_set(struct k3_task_flags *flags,const struct k3_task_flags *mask);
void k3_task_flags_clear(struct k3_task_flags *flags,const struct k3_task_flags *mask);
void k3_task_flags_assign(struct k3_task_flags *flags,const struct k3_task_flags *mask,_Bool enabled);
void k3_task_flags_restore(struct k3_task_flags *flags,const struct k3_task_flags *old,const struct k3_task_flags *mask);
void k3_task_flags_save_set(struct k3_task_flags *flags,const struct k3_task_flags *mask,struct k3_task_flags *added);
#define PF_VCPU (k3_pf_masks[0])
#define PF_IDLE (k3_pf_masks[1])
#define PF_EXITING (k3_pf_masks[2])
#define PF_POSTCOREDUMP (k3_pf_masks[3])
#define PF_IO_WORKER (k3_pf_masks[4])
#define PF_WQ_WORKER (k3_pf_masks[5])
#define PF_FORKNOEXEC (k3_pf_masks[6])
#define PF_MCE_PROCESS (k3_pf_masks[7])
#define PF_SUPERPRIV (k3_pf_masks[8])
#define PF_DUMPCORE (k3_pf_masks[9])
#define PF_SIGNALED (k3_pf_masks[10])
#define PF_MEMALLOC (k3_pf_masks[11])
#define PF_NPROC_EXCEEDED (k3_pf_masks[12])
#define PF_USED_MATH (k3_pf_masks[13])
#define PF_USER_WORKER (k3_pf_masks[14])
#define PF_NOFREEZE (k3_pf_masks[15])
#define PF_KCOMPACTD (k3_pf_masks[16])
#define PF_KSWAPD (k3_pf_masks[17])
#define PF_MEMALLOC_NOFS (k3_pf_masks[18])
#define PF_MEMALLOC_NOIO (k3_pf_masks[19])
#define PF_LOCAL_THROTTLE (k3_pf_masks[20])
#define PF_KTHREAD (k3_pf_masks[21])
#define PF_RANDOMIZE (k3_pf_masks[22])
#define PF_NO_NOTIFY_SIGNAL (k3_pf_masks[23])
#define PF__HOLE__01000000 (k3_pf_masks[24])
#define PF__HOLE__02000000 (k3_pf_masks[25])
#define PF_NO_SETAFFINITY (k3_pf_masks[26])
#define PF_MCE_EARLY (k3_pf_masks[27])
#define PF_MEMALLOC_PIN (k3_pf_masks[28])
#define PF_BLOCK_TS (k3_pf_masks[29])
#define PF__HOLE__40000000 (k3_pf_masks[30])
#define PF_SUSPEND_TASK (k3_pf_masks[31])
#endif
