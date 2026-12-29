<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas

**The native userspace for K-THREE.** Native 27-trit balanced ternary (T27).
A lightweight, self-contained Unix-like userspace with no mandatory GNU,
BusyBox, glibc or systemd dependency in the native runtime design.

The [Linux services profile](docs/linux-services.md) boots a native
kinit supervisor, a separate ksh process and a private control channel.
Run `make boot-services` from the K-THREE root after building this image.
The default disk `k-three.k3d` keeps files under `/data` and supervisor
settings across VM restarts. Use `SERVICES_DISK=` for a temporary session.
Use `kctl --help` for service commands and `journalctl -u console` for console logs.

The [Linux console profile](docs/linux-console.md) links kinit, klibc, ksh,
kutils and kfetch into a native T27 `/init`. Its privileged development console
runs in PID 1 and uses Linux syscalls for terminal and file I/O. Standalone
algorithm tests and POSIX host frontends have separate build targets.

| Component | Implemented | Current execution boundary |
| --- | --- | --- |
| kinit | Service graph/lifecycle/logging/IPC, transaction engine and acknowledged PID1 boot/shutdown coordinator | Linux PID 1 supervisor or in-process console, host reference adapter |
| kctl | Service control and journal queries | Native ksh builtins with private pipes, separate offline host frontend |
| klibc | Character-cell memory/strings, bounded allocator, T27 numbers, runtime/finalizers and C ABI argc/argv/envp entry | Linux startup, I/O, directory, system query, PID and exit traps |
| ksh | Bounded parser/environment, quotes, expansion, cd, pwd, ls, mkdir, touch, rm, cp and mv | Supervised or in-process Linux console, POSIX host process adapter |
| kutils | Stream operations, bounded counts and system reports | Ten Linux multicall applets plus uname, uptime and free in the console, 19 host applets |
| [kfetch](kfetch/README.md) | Guest CPU, ABI, OS, kernel, shell, uptime, tasks, memory and load | Native Linux console and separate host reference |
| klogin | Account parsing, name validation and login denial | Native account core; secure authentication/session backend pending |

```
make                 # build explicit host reference binaries in build/host
make test            # all host unit/integration tests, including original kinit
make debug           # full Trinitas ASan/UBSan suite with leak detection
make native          # real k3cc -> k3asm -> k3ld -> k3vm checks, including kinit
make check           # test + debug + native
make linux-init      # link the T27 /init payload and user symbol map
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
commits remain available. The Linux control client lives in kctl/src. The offline
frontend remains under kinit/kctl.

Read [the Linux handoff](docs/linux-console.md), [full service requirements](docs/kernel-handoff.md),
[architecture and boundaries](docs/architecture.md),
[root filesystem packaging](docs/rootfs.md), component docs, and
[TRINITAS_PROGRESS.md](TRINITAS_PROGRESS.md) for prior milestones and remaining service integration work.
