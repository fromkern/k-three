<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kinit — zero has two sides

The [Linux services profile](../docs/linux-services.md) uses the native
supervisor under `linux/`. The [in-process console](../docs/linux-console.md)
continues to use the portable boot coordinator and inherited descriptors.

```
make                 # host offline plan validator + kctl diagnostic frontend
make test            # strict host unit/integration tests, logs in build/logs
make debug           # host ASan/UBSan with leak detection (outside ptrace)
make native          # real k3cc/k3asm/k3ld and VM algorithm checks
build/kinit-check multi-user.target services/*.service targets/*.target
build/kctl status    # explicit unavailable transport, exits nonzero
```

The local build uses workspace temporary files because the shared /tmp may be
full. Host tools require C11/POSIX, Python3 and the K-THREE repository's already-built native
toolchain. No shared rebuild or kernel changes are performed.

Implemented components:

- [Strict bounded configuration](docs/config.md), direct Exec argument parsing,
  dependency closure, cycles and deterministic startup/reverse shutdown plans.
- [Lifecycle policies](docs/lifecycle.md), real event acknowledgments, restart
  backoff/rate limits, readiness and TERM/KILL timeout actions.
- Combined transaction engine: prerequisite readiness, independent asynchronous
  startup actions, required failure isolation and reaped-dependent-first shutdown.
- [Bounded logging](docs/logging.md), real supplied monotonic timestamps,
  attribution, severity and checked persistence/rotation callbacks.
- [Versioned IPC validation](docs/ipc.md), permission decisions based on trusted
  peer credentials, and a kctl frontend that rejects unavailable operations.
- Real host reference process loading, signals and reaping; this is host evidence.
- Ten extensible target definitions and an illustrative console service.

No dynamic allocation is required by core modules. Capacity exhaustion returns
errors. The engine references immutable caller-owned definitions and has one
bounded runtime record per unit. A caller consumes an action, performs the real
operation and acknowledges its result; it must never acknowledge fake success.
Simple-service spawn acknowledgment means the executable loaded successfully.
Oneshot services become ready after successful exit. Log and health reporting
reflect recorded events, not hardware guesses.

Service activation, reload, shell recovery and restart policy run in
the Linux services profile. Runtime settings and logs live in RAM.
Filesystem mounts, login and persistent service installation remain open.
See the [Linux service contract](../docs/linux-services.md) for the
supported commands and limits.
