<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas

**The native userspace for K-THREE.** Native 27-trit balanced ternary (T27).
A lightweight, self-contained Unix-like userspace with no mandatory GNU,
BusyBox, glibc or systemd dependency in the native runtime design.

Functional portable components and real host reference frontends are implemented.
Standalone native VM execution validates the portable code. Native Linux process
execution and boot remain blocked by the unfinished kernel userspace ABI.

| Component | Implemented | Current execution boundary |
| --- | --- | --- |
| kinit | Service graph/lifecycle/logging/IPC, transaction engine and acknowledged PID1 boot/shutdown coordinator | Native algorithms and host reference process adapter; Linux PID1 pending |
| kctl | Request validation and trusted-peer authorization policy | Host frontend explicitly reports unavailable transport |
| klibc | Character-cell memory/strings, bounded allocator, T27 numbers, runtime/finalizers and C ABI argc/argv/envp entry | Native freestanding runtime; Linux trap wrappers unavailable |
| ksh | Bounded parser/environment, quotes/expansion, pipelines/redirections, list/script foundations | Native parser and pipeline execution layer; real host process adapter |
| kutils | 19 essential applets, stream algorithms, bounded counts | Native runtime application frontend and stream core; host filesystem adapter |
| kfetch | Kernel/host/memory/uptime information from real queries | Host reference; native queries pending |
| klogin | Account parsing, name validation and login denial | Native account core; secure authentication/session backend pending |

```
make                 # build explicit host reference binaries in build/host
make test            # all host unit/integration tests, including original kinit
make debug           # full Trinitas ASan/UBSan suite with leak detection
make native          # real k3cc -> k3asm -> k3ld -> k3vm checks, including kinit
make check           # test + debug + native
make rootfs          # deterministic configuration rootfs and external newc archive
```

The host development environment requires C11/POSIX, Python3, Make and the
K-THREE repository's built native tools. These are build/reference dependencies;
no host executable is packaged as a native program. Sanitizer leak detection
must run outside ptrace. Tools use build/tmp rather than the shared /tmp.

```
PATH="$PWD/build/host/bin:$PATH" build/host/ksh -c 'echo Trinitas | grep Trinitas'
PATH="$PWD/build/host/bin:$PATH" build/host/ksh
build/host/kutils ls
build/host/kfetch
build/host/kinit-check multi-user.target kinit/services/*.service kinit/targets/*.target
build/host/kctl status       # exits3: unavailable native transport
build/host/klogin            # exits3: login denied
```

Host utilities perform real operations with the invoking user's permissions.
Neither host reference execution nor the VM is a security sandbox. Use trusted
programs, scripts and configurations.

The existing kinit moved with Git rename tracking; its source, tests and prior
commits remain available. kctl's shared source remains under kinit/kctl to keep
its protocol coupled to the manager. The new tree does not change the kernel,
compiler, assembler, linker or parent shared build infrastructure.

Read [kernel handoff requirements](docs/kernel-handoff.md),
[architecture and boundaries](docs/architecture.md),
[root filesystem packaging](docs/rootfs.md), component docs, and
[TRINITAS_PROGRESS.md](TRINITAS_PROGRESS.md) for verified results and exact blockers.
