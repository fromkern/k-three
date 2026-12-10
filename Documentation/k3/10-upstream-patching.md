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

`linux/scripts/generate-patch.py` exports the local arch/k3 tree into a proposed
patch. It does not validate against a specific Linux commit, use git format-patch,
prove buildability or certify upstream suitability. The checked-in patch is a
historical 9-trit snapshot and does not describe the current migration. Review
and regenerate only for a defined upstream baseline after the porting issues
are resolved. Preserve GPL and Linux-syscall-note notices in all exported files.
