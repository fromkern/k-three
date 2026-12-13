<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Bounded native program runtime

`trruntime.h` and `src/runtime.c` implement application entry and finalization
through the verified k3cc **C function ABI**. They perform useful runtime work:
validate an argument/environment view, dispatch application code with that view,
register and run reverse finalizers, flush an adapter and request termination.
No standard library, allocator, Linux syscall, inline privileged instruction or
host callback is built into the implementation.

This is not a raw Linux `_start` routine. The kernel has not specified a verified
Linux user entry stack, argv/envp placement, trap convention, process loader or
exit contract. A future loader/assembly adapter must supply mapped objects in a
`struct tr_startup` and call these functions with the documented native C ABI.
The caller uses ordinary full-width pointers; negative encoded native addresses
are not rejected or narrowed. The runtime does not infer pointers from host bytes,
place arguments in invented kernel registers, or interpret a binary initial stack.

## Entry contract

Call `tr_runtime_init` once per runtime, with a caller-owned startup view and
explicit `tr_runtime_limits`. Argument/environment limits are at most32 each;
each string has a character-cell budget of at most2187 including its NUL;
the aggregate argument/environment character-cell budget is at most19683,
also including every NUL. These are explicit resource limits, not architecture
limits. The runtime uses no dynamic allocation and initializes only live fields.
The per-string bound may be smaller than the aggregate bound.

The caller must provide readable vector slots through `argv[argc]` and up to
`envp[environment_limit]`, with each string readable through its first NUL or
through its stated string bound. `argv[argc]` must be null and envp must contain
a null sentinel within its limit. Null argv/envp vectors are rejected; argc0
with a null first vector element and an empty environment are valid. Strings
need no invented binary octet encoding: lengths count native character cells.
Environment entries must have a nonempty name followed by `=`; values may be
empty and may contain more equals signs. Duplicate names preserve the first
value, matching the documented lookup policy instead of rewriting the input.

The initialized runtime borrows argv, envp and their strings. They must remain
valid and immutable through execution/finalization/lookup. A runtime cannot
validate unknown virtual-memory mappings, loader authenticity or caller claims
about object extents. These are preconditions supplied by the real platform.
An init error leaves the previous runtime unchanged; do not use the failed new
startup view. This is a bounded runtime API, not an untrusted-pointer sandbox.

`tr_runtime_getenv` searches only the validated environment count and limits
lookup-name scanning to the string budget. A missing/invalid name returns null.
It exposes a borrowed pointer to the value and does not allocate or copy it.

## Dispatch and cleanup

An initialized runtime is READY. `tr_runtime_atexit` accepts up to27 finalizers
while READY or RUNNING. Registration with a null callback fails. Handlers can
use caller-owned context pointers, whose lifetime must extend through cleanup.
Registering during cleanup is rejected; this bounds finalization work and
prevents a callback from recursively extending the handler list.

`tr_runtime_execute(runtime, program, context, flush, flush_context)` invokes
program using the established native C callback ABI. The program reads
`runtime->startup` and may register additional finalizers. Its return status is
a full signed T27 word, preserving negative values and both architectural ends.
The runtime does not apply host POSIX binary wait-status or eight-bit exit masks.
A host callback returning a status outside the T27 domain is rejected; its
caller can recover by calling finish with a valid status. Such an out-of-domain
native word cannot be produced by the native ABI itself.

`tr_runtime_finish` stores a valid status, enters FINALIZING, consumes handlers
in reverse registration order and then calls optional flush. Every registered
handler runs even if an earlier one returns failure. A nonzero callback result
sets `TR_RUNTIME_CALLBACK` and preserves the first exact result in
`callback_result`; main's status is retained separately. No callback failure is
printed or converted into a claimed successful flush. The runtime reaches
FINISHED once callbacks return. Repeated finish, nested execute or finalizer
registration in that state is rejected.

A program may cooperatively call finish and immediately return; execute then
preserves its explicitly chosen status and finalization result instead of
running cleanup twice. This API does not implement nonlocal exit unwinding.
Finish in that path must receive the desired flush callback/context explicitly.
A callback which never returns still requires a real platform watchdog; the
runtime neither fabricates completion nor claims to interrupt arbitrary C code.

## Termination contract

`tr_runtime_terminate` requires FINISHED. A missing terminator returns
`TR_RUNTIME_UNAVAILABLE` and leaves the runtime FINISHED. A supplied terminator
receives the exact stored T27 status. A real process-exit adapter must not return.
If any terminator returns, even returning zero, the runtime stores that result,
enters RETURNED and reports `TR_RUNTIME_TERMINATION_RETURNED`. It never treats a
returned exit hook as successful process termination or executes a guessed halt
trap. Only a verified Linux process-exit interface can provide that adapter.

Runtime errors are abstract userspace statuses, not Linux errno numbers.
Public state is caller-owned and must not be forged or mutated during callback
execution. This core is single-threaded; synchronization, TLS, signals,
constructors from linker sections and shared-library loading are not supplied.

## Verification

Host strict tests cover valid/invalid vectors, string/total bounds, environment
lookup, exact T27 status, handler capacity, reverse order, flush failure,
reentrancy rejection and returned termination. ASan/UBSan with leak detection
pass. The freestanding harness exercises actual argv/envp dispatch, callbacks,
reverse cleanup, signed T27 minimum and explicit returned termination. It
compiles/assembles/links with real k3cc/k3asm/k3ld and halts with r0=42 in k3vm.
This is native C runtime execution, not proof of kernel Linux userspace entry.

The separate trentry.h/entry.c layer turns normal C ABI argc/argv/envp arguments
into validated runtime dispatch without a compiler-generated zero-argument main.
Its four arguments occupy the documented compiler registers; no host pointer or
argument narrowing occurs. The caller supplies options (runtime, limits, program,
context and optional flush). Program status remains separate from dispatch errors.
The runtime must be fresh or no longer in use; reentrant initialization of the same
borrowed context is not supported. klibc/tests/entry_loader.s is a VM fixture that
passes actual relocated string vectors to this entry, including high signed
pointer encodings, and checks r0=42 after dispatch. It uses HALT for the fixture,
not a guessed Linux exit trap. A real loader/termination binding remains blocked.
