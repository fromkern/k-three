# Native upstream architecture port status

The native build uses the Linux 6.18.67 source pinned in
[upstream.json](../../upstream.json). Start with the
[Trinitas build and test guide](../../../Documentation/k3/36-trinitas-linux.md)
and [boot interfaces](../../../Documentation/k3/34-native-boot-interfaces.md).
The build script creates a shadow, applies the ordered native patches,
prepares the kernel with Kbuild, and links a selected set of audited objects.
The full upstream vmlinux target has additional unresolved build issues.

## Architecture boundary

Keep the target compiler guard. Several files also contain historical
host-side code. Only the native T27 branches participate in the kernel
image. The architecture uses full-word pointers, 729-cell pages and UP
local IRQ serialization. The T27 NOMMU profile gives each executable
its own user ASID. Supervisor accesses to user mappings go through
checked aliases. The raw console uses character device 5,1 and the MMIO
UART. Its driver is enabled by the embedded initramfs configuration.

The [Linux console profile](../../../trinitas/docs/linux-console.md)
describes the current syscall subset and command limits. User process
creation, signals, job control, TTY line disciplines and the full service
manager need further work. Test architecture changes in K3VM with host
syscalls disabled and keep both link maps with any execution evidence.
