# Linux source integration

The [Linux port guide](../../linux/README.md) covers the bootable T27
profile for Linux 6.18.67. The [manifest](../../linux/upstream.json)
pins the source archive. The [prepare script](../../linux/scripts/probe-native-prepare.py)
creates an isolated kernel build tree, copies the architecture and native
helpers, and applies the [ordered patch series](../../linux/native/patches/).
It records the patch digests and Kbuild results in `report.json` in the
work directory. Keep the original Linux tree available for unchanged
source files.

For architecture work, inspect the prepared `source/arch/k3/` and
`out/.config`. To reproduce changes, update the tracked source or the
patch series, then prepare a fresh tree. The [full-image tests](36-trinitas-linux.md#full-kbuild-image)
check the final Kbuild link and guest execution.

## Separate probes and historical exports

`linux/scripts/probe-upstream.py` extracts a verified archive into a new
scratch directory and runs upstream Makefiles. The [toolchain probes](17-native-toolchain.md)
test specific Kbuild rules. The host simulator `k3linux` and the assembly
demo `vmlinux.k3` are independent of these tests.

`python3 linux/scripts/generate-patch.py` exports the local tree to
`build/k3-architecture.patch` as an explicitly incomplete RFC. The output is
deterministic, preserves source bytes/notices and asserts no contributor sign-off.
Git apply round-trip tests pass; this establishes patch validity, not kernel
buildability. The checked-in `linux/patches/` file remains a historical 9-trit
snapshot. See [supervisor controls](12-supervisor-control.md) and
[the native Linux ABI](13-native-linux-abi.md) for implemented interfaces and limitations.
