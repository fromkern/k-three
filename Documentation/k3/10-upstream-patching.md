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
Kconfig generation passes; target compilation stops because no K3 target GNU C
compiler exists locally. Kbuild now rejects host x86 compilers instead of
manufacturing `__K3__` with a flag. This does not resolve later header/ABI errors.

`python3 linux/scripts/generate-patch.py` exports the local tree to
`build/k3-architecture.patch` as an explicitly incomplete RFC. The output is
deterministic, preserves source bytes/notices and asserts no contributor sign-off.
Git apply round-trip tests pass; this establishes patch validity, not kernel
buildability. The checked-in `linux/patches/` file remains a historical 9-trit
snapshot. See [LINUX_PORT_REPORT.md](../../LINUX_PORT_REPORT.md) for exact results,
reproduction commands, implemented supervisor controls and remaining blockers.
