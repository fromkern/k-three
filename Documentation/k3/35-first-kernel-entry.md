<!-- SPDX-License-Identifier: EUPL-1.2 -->
# First upstream Linux entry on K-THREE

Linux 6.18.67 with the K3 overlay through 0403, UP NOMMU, boot_defconfig.
The native linker resolved all 307 selected Kbuild objects into 2,706,247
cells. This image is distinct from the full Kbuild vmlinux target. Its
SHA-256 is `e79ce3763a8392b1253147ebfccc4e034ff7ce5060225cd9dc1acbde0ce993c7`.
Rebuilding changes the build stamp and can move symbols.

## Supervisor execution

The VM started directly at the linked reset address with control MMIO
enabled and a 128 MiB backing limit. These are first visits recorded in
ASID zero, kernel mode, using this image's relocation map.

| Linked symbol | Cell address | Instruction |
| --- | ---: | ---: |
| start | 1594323 | 1 |
| fn_k3_boot_start | 4177170 | 7 |
| fn_k3_boot_bind_task | 1594564 | 1085 |
| fn_start_kernel | 4180436 | 2830 |
| fn_boot_cpu_init | 4208761 | 3450 |
| fn__printk | 2520696 | 9834 |
| fn_setup_arch | 4177321 | 916406 |
| fn_register_console | 2511348 | 918313 |
| fn_writeb | 2689817 | 2635065 |
| fn_k3_iowrite_word | 2689727 | 2635132 |
| fn_panic | 2532450 | 3592127 |

The first 8,000,000 instructions produced 322 UART octets. Excerpts follow.

```text
Linux version 6.18.67 (deniz@kita) (K-THREE native T27 compiler driver 0.1.0 (K3O/native ELF transport; no GNU/kernel ABI compatibility claim), K3 linker 0.1.0) #31 Sat Dec 26 19:11:30 +03 2026
printk: legacy bootconsole [k30] enabled
Kernel panic - not syncing: setup_command_line: Failed to allocate 0x00000000001 bytes
```

The VM returned 3 at the instruction limit with status running. The
kernel had no registered boot RAM at this point. This failure preceded
scheduler startup, interrupt initialization and any attempt to run init.

## Repeating the measurement

Use a prepared upstream boot_defconfig work directory and a fresh output
directory. The audit and the VM must use the same Kbuild objects.

```sh
python3 linux/scripts/audit-native-link.py --workdir "$work" --build --large-image
python3 linux/scripts/trace-native-boot.py --workdir "$work" --output "$capture" --steps 8000000
```

The second command checks the linked layout against the audit, then runs
the native image. It returns the VM status. Inspect `execution.json`,
`selected.map.json`, `instructions.gz`, `guest.stdout` and `uart.bin`
together. Later kernels may require a different observation interval.
