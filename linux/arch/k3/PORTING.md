# Native upstream architecture port status

Follow the [Linux build guide](../../README.md) for Linux 6.18.67.
The build copies this directory into a separate kernel source tree.
The [ordered patches](../../native/patches/) adapt both the architecture
files and upstream subsystems. Inspect the resulting
`source/arch/k3/` when debugging the code that Kbuild actually compiles.
The `--vmlinux` path runs Kbuild through the final link and boots the
packed image with `make boot-vmlinux`. Omitting the flag selects the
earlier object list.

## Architecture boundary

Keep the target compiler guard. Several files also contain historical
host-side code. Only the native T27 branches participate in the kernel
image. The architecture uses full-word pointers, 729-cell pages and UP
local IRQ serialization. The T27 NOMMU profile gives each executable
its own user ASID. Supervisor accesses to user mappings go through
checked aliases. The raw console uses character device 5,1 and the MMIO
UART. Its driver is enabled by the embedded initramfs configuration.

## Validation

Use the [full-image checks](../../../Documentation/k3/36-trinitas-linux.md#full-kbuild-image)
to exercise PID 1, fork, exec, pipes, job control and redirects with host
syscalls disabled. Keep `System.map`, `vmlinux.map.json`, `init.map.json`
and `kbox.map.json` with the matching image and traces. Check the ASID
and CPU mode alongside the PC because user images share a virtual base.
The [process ABI](../../../Documentation/k3/03-syscall-abi.md#process-abi-in-the-t27x-profile)
lists supported signals and the remaining syscall gaps.
