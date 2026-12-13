<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kinit checkpoint — 2026-12-13

Working directory: ~/k-three/trinitas/kinit, inside parent repository on main.
Relocated into Trinitas without removing features or tests; Git follows the rename.
All changes are kinit-owned. No branch, push, kernel/toolchain/shared build edits
or edits to pre-existing licensing/user changes. Slogan: zero has two sides.

## Implemented

- Allocation-free strict parser: 32-unit registry, bounded names/Exec/arguments,
  duplicate/unknown directives, control/NUL rejection, direct tokenization with
  quotes/escapes, T27 range/overflow checks and line diagnostics. Enabled uses
  explicit -1/0/+1 semantics; unknown values reject.
- Required/optional dependency closure, missing-required rejection, cycles,
  name-deterministic topological order and reverse shutdown plans. Ten boot
  targets and console example. Targets themselves perform no OS operation.
- Seven-state lifecycle, simple/oneshot/notify core modes, actual-event readiness,
  restart policies, capped exponential backoff, rate limiting, monotonic elapsed
  timeouts and acknowledged TERM/KILL/reap. Configuration exposes simple/oneshot;
  notify remains API-only until authenticated readiness transport exists.
- Combined engine: prerequisites gate startup, independent services can have
  simultaneous outstanding processes, terminal required failures block/stop
  dependents, unrelated services continue. Shutdown waits for each dependent's
  actual reap before stopping its provider. Terminal blocked units require a new
  transaction; reload/recovery of a whole transaction is not implemented.
- Bounded 27-record log ring, severity, real supplied timestamps, attribution,
  checked persistent sink/rotation interface and memory/drop limits. Persistent
  filesystem sink, output capture and terminal colors are not implemented.
- Version1 text IPC codec, all requested command names, bounded exact framing,
  credential-based authorization. Host kctl validates requests and exits3 for
  unavailable transport; dispatch/responses/native executable are not implemented.
- Host offline plan validator. Host-only real fork/execve error handshake,
  minimal child environment, signal reset, kill/waitpid and monotonic clock adapter.

## Verified

make test: all five host groups pass with C11, -Wall -Wextra -Wpedantic -Werror.
Parser suite has 69 parse cases plus graph capacity/order/cycle checks; lifecycle
has seven scenario groups. Other groups cover bounded logs and rotation failures,
IPC/permissions, actual host process operations and transaction integration.
No dynamic allocator exists in the portable core; exhaustion means fixed-table,
input, token or logging-capacity behavior rather than simulated malloc success.

make debug: the same five host groups pass ASan/UBSan and leak detection
outside ptrace. Successful output is retained in build/logs/*-sanitize.log.
The sandbox LSan ptrace failure is environmental and was not suppressed.
Shared /tmp was full; test runners use build/tmp for their own scratch files.

make native: four separate harnesses (config/graph, lifecycle, engine,
logging/IPC) compile with actual k3cc, assemble relocatable K3O with k3asm, link
with k3ld and execute in k3vm at bases 1000000 and 3812798743493. All eight runs
halt with r0=42. VM default one-million instruction limit is unchanged.
build/native/results.json and per-group logs retain evidence.
The parser initializes live fields rather than sweeping unused word-character
storage. Harness stack5900 stays in mapped low RAM below MMIO; arbitrary high
--stack maps only a single page and is insufficient for graph scratch space.
These are native standalone algorithms, not native Linux userspace or PID1.

build/kinit-check multi-user.target services/*.service targets/*.target
validates the example startup plan early → local-fs → sysinit → basic → console
→ multi-user. Output says explicitly no operations executed (build/logs/plan.log).
build/kctl status exits3 and reports unavailable (build/logs/kctl.log).

## Blockers and next steps

Full audit and exact required interface semantics: [docs/platform.md](docs/platform.md).
Parent Linux checkpoint has no linked upstream vmlinux/boot; current host syscall
simulation has constant-success execve/pipe/dup paths and conflicting trap ABIs.
Those are not suitable native bindings. Core modules require no such workaround.

1. Agree native executable entry, syscall trap/register/error contract and native
   UAPI layouts with the kernel port; verify real exec/clone/wait/signal/fd/clock.
2. Implement native process/console/mount adapters with real error propagation,
   PID1 validation, orphan reaping, atomic event wait and recovery loop.
3. Implement authenticated IPC transport/dispatch/responses, native kctl, persistent
   enable/disable and transactional reload; add actual output capture/log sink.
4. Add real rescue/emergency child sessions and graceful sync/reboot/poweroff.
5. Generate native Linux executables, package an initramfs, boot upstream Linux
   with /sbin/kinit as PID1 and prove independent shell/restart/reap/control/shutdown.

No initramfs or install target mislabels the algorithm test harness as init.
No synthetic boot logs, guessed syscalls, direct MMIO or fake successful operations
are added. Native Linux execution, PID1 integration and final boot completion
remain unverified and blocked; implemented/tested/planned boundaries are explicit.
