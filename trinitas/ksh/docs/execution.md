<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native-capable pipeline execution

src/execute.c consumes existing validated parser plans through ksh_exec.h. It
requires no host libc, binary wait encoding, privileged hardware or Linux trap
convention. File descriptors and PIDs remain signed native scalars with explicit
domains; all pointers retain native width. The operations table is a userspace
interface for a future verified kernel adapter, not a claimed kernel API.

All pipeline processes are spawned before waiting, so independent stages run
concurrently. The executor precreates bounded pipes, applies input/output/error
redirection, transfers a child launch descriptor plan to the adapter, closes
parent-owned descriptors and waits for each child. spawn success means that a
real child is owned; executable failure is reported through its actual wait
status. It does not imply readiness or successful exec. Builtins and environment
mutation remain separate from this external-command executor.

Adapters must return0 or a negative error, unique owned descriptors>=3 and unique
owned PIDs>1. A launch supplies stdin/stdout/stderr plus every inherited private
fd the child must close after duplicating selected streams. This handles redirected
pipeline endpoints without leaving writers artificially open. Adapter outputs and
parser plans are trusted validated data, not arbitrary untrusted C structs.

On pipe/open/spawn/close/wait failure, the executor retains the first adapter
error, closes remaining private descriptors, cancels unresolved children and
attempts to reap every one. It never signals a child already reaped. Cleanup
errors remain visible. The result retains all child PIDs and per-child wait flags
so a caller can recover any unresolved process instead of losing ownership.
A close is not retried after failure: its ownership semantics must be specified
by the real adapter to avoid closing a reused descriptor. There is no scheduler,
background job control, service readiness or timeout claim here.

src/host_exec.c supplies a real POSIX reference adapter with fork/execve, pipes,
redirection, signal reset, managed PATH/environment, cancel and waitpid. It is
excluded from native builds. The original host shell and tests are preserved;
this adapter independently verifies the portable backend through actual process
operations. Native tests use deterministic callback fixtures and prove algorithm
execution only. Existing host-shell expansion and scripting limitations remain.
