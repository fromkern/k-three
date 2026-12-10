# Signal experiments

The host-side `linux/arch/k3/kernel/signal.c` stores per-slot actions and pending
bits. Its tests check registration and pending signal retrieval. It does not
implement a complete guest signal frame, handler delivery or sigreturn ABI.

Default fatal handling currently acts on the current scheduler task rather
than fully dispatching to an arbitrary target task; do not rely on interprocess
signal semantics. Trap-to-signal mapping is a separate helper. ERET only restores
the VM's single exception context and is not a POSIX signal restoration mechanism.
