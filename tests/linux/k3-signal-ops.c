/* SPDX-License-Identifier: EUPL-1.2 */
#define COMPILE_OFFSETS
#include <linux/sched.h>
#include <linux/signal.h>
#include <asm/ptrace.h>
int k3_signal_ops(void);
int k3_signal_ops(void)
{
	sigset_t a, b, c;
	int n;

	struct k3_exception_frame from_kernel = { 0 };
	struct k3_exception_frame from_user = { 0 };
	from_user.saved_mode = 1;
	if (!user_mode(&from_user.regs) || user_mode(&from_kernel.regs)) return 20;

	sigemptyset(&a);
	sigemptyset(&b);
	if (!sigisemptyset(&a) || k3_next_signal(&a, &b)) return 1;
	for (n = 1; n <= _NSIG; n++) {
		sigaddset(&a, n);
		if (!sigismember(&a, n)) return 2;
	}
	sigfillset(&c);
	if (c.sig[2] != 29524UL || !sigequalsets(&a, &c)) return 3;
	signotset(&c);
	if (!sigisemptyset(&c) || c.sig[2]) return 4;
	for (n = 1; n <= _NSIG; n++) {
		sigdelset(&a, n);
		if (sigismember(&a, n)) return 5;
	}
	if (!sigisemptyset(&a)) return 6;
	siginitset(&a, k3_sigmask_union(sigmask(1), sigmask(SIGSYS)));
	sigaddset(&a, 64);
	if (k3_next_signal(&a, &b) != SIGSYS) return 7;
	sigaddset(&a, SIGILL);
	if (k3_next_signal(&a, &b) != SIGILL) return 8;
	sigaddsetmask(&b, SIG_KERNEL_COREDUMP_MASK);
	if (k3_next_signal(&a, &b) != 1) return 9;
	sigaddset(&b, 1);
	if (k3_next_signal(&a, &b) != 64) return 10;
	siginitsetinv(&c, sigmask(64));
	sigandnsets(&a, &a, &c);
	if (!sigismember(&a, 64) || sigismember(&a, SIGSYS)) return 11;
	sigorsets(&a, &a, &c);
	if (a.sig[2] != 29524UL) return 12;
	sigandsets(&a, &a, &b);
	if (!sigequalsets(&a, &b)) return 13;
	if (!sig_kernel_ignore(SIGWINCH) || !sig_kernel_coredump(SIGSYS) ||
	    !sig_specific_sicodes(SIGPOLL) || sig_kernel_ignore(SIGRTMIN) ||
	    !sig_kernel_only(SIGKILL) || !sig_kernel_stop(SIGTSTP)) return 14;
	sigdelsetmask(&a, SIG_KERNEL_COREDUMP_MASK);
	if (sigtestsetmask(&a, SIG_KERNEL_COREDUMP_MASK) ||
	    !sigismember(&a, 1)) return 15;
	return 0;
}
