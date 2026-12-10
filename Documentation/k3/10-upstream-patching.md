# Preliminary Linux work

No completed bootable upstream Linux port is demonstrated. There is no verified
k3-elf-gcc toolchain in this repository. `k3linux` compiles host C simulation
modules; `vmlinux.k3` is assembled custom demo code. These are not an upstream
kernel build or boot test.

The architecture tree mixes host simulator dependencies and upstream-shaped
headers. `stdio`, VM objects, incompatible page assumptions, partial syscall
layouts, duplicate schedulers and context handling need substantial redesign.
Most subsystem-named assembly modules are constant-return stubs. The ten C files
under tests/kernel merely print PASS and provide no assertions; they are not
wired into make test and must not be counted as coverage.

The current probe baseline is pinned Linux 6.18.67, with checksum and archive URL
in `linux/upstream.json`. `linux/scripts/probe-upstream.py` extracts a verified
archive into a new scratch directory and runs the actual upstream Makefiles.
The native driver now produces real T27 assembly/K3O objects without claiming
GNU compatibility. Native tool-selection/version patches allow actual ARCH=k3
configuration to complete. A Kbuild object-rule probe compiles native components
with three real upstream compiler headers and verifies executable results.
Top-level prepare remains blocked by unsupported compiler/ABI flags, starting
with `-fshort-wchar`. Host x86 compilers remain rejected. See the
[native toolchain](17-native-toolchain.md) for exact scope and commands.

`python3 linux/scripts/generate-patch.py` exports the local tree to
`build/k3-architecture.patch` as an explicitly incomplete RFC. The output is
deterministic, preserves source bytes/notices and asserts no contributor sign-off.
Git apply round-trip tests pass; this establishes patch validity, not kernel
buildability. The checked-in `linux/patches/` file remains a historical 9-trit
snapshot. See [supervisor controls](12-supervisor-control.md) and
[the native Linux ABI](13-native-linux-abi.md) for implemented interfaces and limitations.
