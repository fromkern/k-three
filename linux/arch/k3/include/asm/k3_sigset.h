/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_SIGSET_H
#define K3_NATIVE_SIGSET_H

#include <asm/k3_bitmap.h>

_Static_assert(_NSIG == 64 && _NSIG_BPW == 27 && _NSIG_WORDS == 3,
	       "unexpected native signal layout");

/* Only the first ten flags of the last word belong to the signal set.
 * Callers serialize mutation, as in the generic non-atomic operations.
 */
static inline unsigned int k3_signal_index(int sig)
{
	if (sig < 1 || sig > _NSIG)
		__builtin_trap();
	return sig - 1;
}

static inline void sigaddset(sigset_t *set, int sig)
{
	__set_bit(k3_signal_index(sig), set->sig);
}

static inline void sigdelset(sigset_t *set, int sig)
{
	__clear_bit(k3_signal_index(sig), set->sig);
}

static inline int sigismember(const sigset_t *set, int sig)
{
	return k3_test_flag_cell(k3_signal_index(sig), set->sig);
}

static inline int sigisemptyset(const sigset_t *set)
{
	return bitmap_empty(set->sig, _NSIG);
}

static inline int sigequalsets(const sigset_t *a, const sigset_t *b)
{
	return bitmap_equal(a->sig, b->sig, _NSIG);
}

static inline void sigemptyset(sigset_t *set)
{
	bitmap_zero(set->sig, _NSIG);
}

static inline void sigfillset(sigset_t *set)
{
	bitmap_fill(set->sig, _NSIG);
	set->sig[2] = BITMAP_LAST_WORD_MASK(_NSIG);
}

static inline void signotset(sigset_t *set)
{
	bitmap_complement(set->sig, set->sig, _NSIG);
}

static inline void sigorsets(sigset_t *dst, const sigset_t *a, const sigset_t *b)
{
	bitmap_or(dst->sig, a->sig, b->sig, _NSIG);
}

static inline void sigandsets(sigset_t *dst, const sigset_t *a, const sigset_t *b)
{
	bitmap_and(dst->sig, a->sig, b->sig, _NSIG);
}

static inline void sigandnsets(sigset_t *dst, const sigset_t *a, const sigset_t *b)
{
	bitmap_andnot(dst->sig, a->sig, b->sig, _NSIG);
}

/* Even the traditional 32-signal groups span multiple T27 words.
 * Pass masks by value and combine them using set algebra.
 */
static inline sigset_t sigmask(int sig)
{
	sigset_t set;

	sigemptyset(&set);
	sigaddset(&set, sig);
	return set;
}

#define rt_sigmask(sig) sigmask(sig)

static inline sigset_t k3_sigmask_union(sigset_t a, sigset_t b)
{
	sigorsets(&a, &a, &b);
	return a;
}

static inline void sigaddsetmask(sigset_t *set, sigset_t mask)
{
	sigorsets(set, set, &mask);
}

static inline void sigdelsetmask(sigset_t *set, sigset_t mask)
{
	sigandnsets(set, set, &mask);
}

static inline int sigtestsetmask(const sigset_t *set, sigset_t mask)
{
	return bitmap_intersects(set->sig, mask.sig, _NSIG);
}

static inline void siginitset(sigset_t *set, sigset_t mask)
{
	bitmap_copy_clear_tail(set->sig, mask.sig, _NSIG);
}

static inline void siginitsetinv(sigset_t *set, sigset_t mask)
{
	bitmap_complement(set->sig, mask.sig, _NSIG);
}

static inline int siginmask(int sig, sigset_t mask)
{
	return sig > 0 && sig < SIGRTMIN && sigismember(&mask, sig);
}

/* Keep each default-action predicate and its corresponding set together. */
#define K3_SIG_ONLY(X) X(SIGKILL) X(SIGSTOP)
#define K3_SIG_STOP(X) X(SIGSTOP) X(SIGTSTP) X(SIGTTIN) X(SIGTTOU)
#define K3_SIG_CORE(X) X(SIGQUIT) X(SIGILL) X(SIGTRAP) X(SIGABRT) X(SIGFPE) \
	X(SIGSEGV) X(SIGBUS) X(SIGSYS) X(SIGXCPU) X(SIGXFSZ)
#define K3_SIG_IGNORE(X) X(SIGCONT) X(SIGCHLD) X(SIGWINCH) X(SIGURG)
#define K3_SIG_CODES(X) X(SIGILL) X(SIGFPE) X(SIGSEGV) X(SIGBUS) X(SIGTRAP) \
	X(SIGCHLD) X(SIGPOLL) X(SIGSYS)
#define K3_SIG_SYNC(X) X(SIGSEGV) X(SIGBUS) X(SIGILL) X(SIGTRAP) X(SIGFPE) X(SIGSYS)
#define K3_SIG_MATCH(n) || sig == (n)
#define K3_SIG_ADD(n) sigaddset(&set, (n));
#define K3_SIG_GROUP(name, members) \
static inline int name(int sig) \
{ \
	return (0 members(K3_SIG_MATCH)); \
} \
static inline sigset_t name##_mask(void) \
{ \
	sigset_t set; \
	sigemptyset(&set); \
	members(K3_SIG_ADD) \
	return set; \
}

K3_SIG_GROUP(sig_kernel_only, K3_SIG_ONLY)
K3_SIG_GROUP(sig_kernel_stop, K3_SIG_STOP)
K3_SIG_GROUP(sig_kernel_coredump, K3_SIG_CORE)
K3_SIG_GROUP(sig_kernel_ignore, K3_SIG_IGNORE)
K3_SIG_GROUP(sig_specific_sicodes, K3_SIG_CODES)
K3_SIG_GROUP(k3_sync_signal, K3_SIG_SYNC)
#undef K3_SIG_GROUP
#undef K3_SIG_ADD
#undef K3_SIG_MATCH
#undef K3_SIG_ONLY
#undef K3_SIG_STOP
#undef K3_SIG_CORE
#undef K3_SIG_IGNORE
#undef K3_SIG_CODES
#undef K3_SIG_SYNC

#define SIG_KERNEL_ONLY_MASK sig_kernel_only_mask()
#define SIG_KERNEL_STOP_MASK sig_kernel_stop_mask()
#define SIG_KERNEL_COREDUMP_MASK sig_kernel_coredump_mask()
#define SIG_KERNEL_IGNORE_MASK sig_kernel_ignore_mask()
#define SIG_SPECIFIC_SICODES_MASK sig_specific_sicodes_mask()
#define sig_fatal(t, signr) \
	(!sig_kernel_ignore(signr) && !sig_kernel_stop(signr) && \
	 (t)->sighand->action[(signr)-1].sa.sa_handler == SIG_DFL)

/* SIGSYS is in word two. Determine priority across all standard signals
 * before falling back to the lowest deliverable signal, including RT.
 */
static inline int k3_next_signal(const sigset_t *pending, const sigset_t *blocked)
{
	unsigned long first = find_first_andnot_bit(pending->sig, blocked->sig, _NSIG);
	unsigned long i = first;

	while (i < SIGRTMIN - 1) {
		if (k3_sync_signal(i + 1))
			return i + 1;
		i = find_next_andnot_bit(pending->sig, blocked->sig, SIGRTMIN - 1, i + 1);
	}
	return first == _NSIG ? 0 : first + 1;
}
#endif
