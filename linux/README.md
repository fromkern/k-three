<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Linux on K-THREE

The patched Linux **6.18.67** kernel boots in K3VM on one native T27 CPU.
Kbuild links `vmlinux`. The VM executes the kernel's reset vector and
`start_kernel()`, prints Linux messages over the UART and runs Trinitas
`/init` as PID 1. The interactive shell can launch processes, connect
pipelines and manage background jobs.

This is an experimental, out-of-tree port. The tested target is
`ARCH=k3` with `trinitas_defconfig` and a built-in RAM filesystem.
The [services profile](../trinitas/docs/linux-services.md) additionally
mounts [T27FS](../Documentation/k3/38-t27fs.md) on `/data` when K3VM
attaches a persistent disk. T27FS v2 supports native T27X execution
from `/data`. The kernel and PID 1 still load from the image.
The [execution record](../Documentation/k3/36-trinitas-linux.md#verified-execution)
identifies the image and the guest instructions behind these results.

## Build and boot

Start at the repository root on a 64-bit Linux host. Use the
[project build tools](../README.md#build-and-run) plus GCC for kernel
host tools, Flex, Bison, bc, Perl and the usual Linux build utilities.
The download below uses curl, tar and xz. Skip it if you already have
a clean, extracted Linux 6.18.67 tree.

The [source manifest](upstream.json) pins the archive and SHA-256.
The digest check below verifies those bytes against the repository pin.
The manifest records no independent signature verification.

```sh
(
    set -eu
    mkdir -p build/upstream
    cd build/upstream
    curl -fLO https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.67.tar.xz
    echo '5101aecb9198c8153f6915b5f5186333b8e5f01b7f19ae465f39c14dc3a0a54c  linux-6.18.67.tar.xz' | sha256sum -c -
    tar -xf linux-6.18.67.tar.xz
)
```

Choose a **new** build directory outside the Linux source tree. Keep the
source tree in place because the build links to unchanged directories.

```sh
linux/scripts/build-trinitas.sh --vmlinux build/upstream/linux-6.18.67 build/trinity/final
make boot-vmlinux
```

On later boots run just `make boot-vmlinux`. For another build directory
use `make boot-vmlinux VMLINUX_WORK=/path/to/work`. The launcher loads
`out/vmlinux.k3b`, enables supervisor controls and attaches the terminal
to the UART with host syscall services disabled.

Wait for the kernel log, `Trinitas kinit (PID 1)` and the `ksh$` prompt.
The reference VM executes over a billion instructions before entering
userspace in the recorded build. At the prompt try these commands.

```sh
pid
run pid
ping 127.0.0.1
kfetch --full
cat /etc/os-release | grep NAME > names
cat < names
pause &
jobs
fg
```

The first two commands show the shell PID and a child's PID. Press **Ctrl-C**
to interrupt the foreground job. **Ctrl-]** stops the VM immediately.
Guest files disappear on restart. Use a trusted terminal, as anyone at
the prompt controls PID 1.

For [KWM](../Documentation/k3/37-framebuffer-kwm.md), run `make boot-kwm`
from a graphical host session with Python Tk. At the guest prompt,
`kwm --check` tests pixel readback and `kwm` opens the display.
The readback check also works on the UART-only launcher.

## How the port works

* **Source and build.** The [build script](scripts/build-trinitas.sh)
  prepares a separate source tree with [arch/k3](arch/k3/),
  [native helpers](native/) and [ordered patches](native/patches/).
  These adapt Linux code that assumes binary page masks, bit fields and
  fixed-width arithmetic. The [compiler and linker](../Documentation/k3/17-native-toolchain.md)
  target K-THREE. Host tools handle preprocessing and build metadata.
* **Memory.** A T27 pointer represents any of the `3^27` cell addresses.
  One C character occupies one cell. A page holds 729 cells. Linux runs
  in NOMMU mode with 4,782,969 RAM cells. K3VM checks permissions and
  address-space IDs separately. The 128 MiB VM limit counts host backing
  storage. See the [memory accounting](../Documentation/k3/36-trinitas-linux.md#memory-accounting).
* **Kernel entry.** [head.S](arch/k3/kernel/head.S) sets the stack and
  trap vector. The kernel enters upstream initialization, sets up its
  scheduler and opens the [UART console](arch/k3/kernel/console.c).
  The [image packer](../tools/k3vmlinux.py) converts the linked ELF load
  segments to K3B before execution. ELF encodes each native cell in
  eight octets for transport.
* **Userspace.** The [initramfs builder](scripts/make-t27-initramfs.py)
  packages T27X executables for `/init`, `/bin/kbox` and `/bin/kwm` in a T27R archive.
  Linux loads them through the [binary format handler](arch/k3/kernel/binfmt.c).
  User code invokes Linux via `TRAP #0`. See the [syscall ABI](../Documentation/k3/03-syscall-abi.md#native-linux-entry-and-syscalls)
  and [process entry layout](../Documentation/k3/36-trinitas-linux.md#native-records-and-process-entry).

## IPv4 networking

The Trinitas `vmlinux` profile includes [KNet](NETWORKING.md), a guest
IPv4 driver behind `/dev/knet`. Try `ping -v 127.0.0.1` in ksh. The
[optional K3NIC launcher](NETWORKING.md#external-ethernet) adds Ethernet,
ARP and outbound ICMP, UDP and TCP through a user-mode NAT gateway.
Run `make boot-knet KNET_NAT=1` with the KNet build. In ksh,
`wget http://example.com` saves the response to a new `index.html`.
The [HTTP client](NETWORKING.md#http-downloads) supports one connection
at a time. With the optional K3Crypto peripheral,
`wget https://example.com` uses the [guest TLS 1.3 client](NETWORKING.md#https)
and the host trust store. A general socket API is still missing.

The separate upstream Linux `NET` and `INET` port uses `network_defconfig`.
Kbuild compiles its ping socket, IPv4 protocol registration and loopback
driver individually. The full upstream network configuration still has
compilation blockers.

## Scope and verification

The [full-image tests](../Documentation/k3/36-trinitas-linux.md#full-kbuild-image)
check the link maps, UART exchange, child execution, job control and
file redirection. Run these separately from the project regressions
(`make test`) and sanitizer suite (`make debug`).
The [first missing-init panic](../Documentation/k3/35-first-kernel-entry.md)
and `make boot-trinitas` used earlier selected-object images. The host
simulator `k3linux` and [assembly demo](kernel/vmlinux.s) are separate.

Kbuild reports missing syscall warnings during `prepare`. Its generic
Linux checklist covers a wider interface than the 87 selectors declared
by K3. The [link audit](../tests/test_linux_syscalls.py) checks those
selectors against the native dispatcher and linked symbols.

The current kernel profile has no SMP, loadable modules, general TTY
line discipline or hardware entropy source. User-installed signal
handlers, `CLONE_THREAD` and `CLONE_SETTLS` are unsupported. Programs
must target the [native T27 ABI](../Documentation/k3/13-native-linux-abi.md).
This profile does not run conventional Linux distribution binaries.
