<!-- SPDX-License-Identifier: EUPL-1.2 -->
# First upstream Linux entry on K-THREE

This page records the earlier selected-object builds. The
[full Kbuild image](36-trinitas-linux.md#verified-execution) now runs
Trinitas as PID 1. Use the [Linux build guide](../../linux/README.md)
to reproduce the current boot.

## Initial entry before RAM registration

Linux 6.18.67 with the K3 overlay through 0403, UP NOMMU, boot_defconfig.
The native linker resolved all 307 selected Kbuild objects into 2,706,247
cells. This image is distinct from the full Kbuild vmlinux target. Its
SHA-256 is `e79ce3763a8392b1253147ebfccc4e034ff7ce5060225cd9dc1acbde0ce993c7`.
Rebuilding changes the build stamp and can move symbols.

### Supervisor execution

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

## First missing-init panic

Linux 6.18.67 boot_defconfig, UP NOMMU, overlays through 0415. The
selected image contains 318 Kbuild objects and 2,727,388 cells. The link
audit found no missing objects, unresolved references or duplicate strong
definitions in this set. The separate full vmlinux target still failed
during compilation.

The first capture used K3B SHA-256
`a4217baf237b264572b06208287517932472ee1ff87ed1746662c88305b7e548`.
A full early trace and a filtered long trace agree on the entry PCs
and the first UART bytes. The filtered trace uses the VM's last fetched
PC after each instruction, including redirection to the IRQ vector.

| Linked symbol | Cell address | First fetch |
| --- | ---: | ---: |
| start | 1594323 | 1 |
| fn_start_kernel | 4201496 | 1416 |
| fn__printk | 2521354 | 8153 |
| fn_k3_boot_write | 1596595 | 1161577 |
| fn_sched_init | 4212200 | 284542260 |
| fn_do_IRQ | 1596911 | 318438659 |
| fn_tick_handle_periodic | 2183612 | 318494802 |
| fn_rest_init | 1598902 | 456891626 |
| fn_k3_ret_from_fork | 1595404 | 482495018 |
| fn_kernel_init | 1599336 | 482595842 |
| fn_mount_root | 4207459 | 833479318 |
| fn_free_initmem | 1596181 | 834334428 |
| fn_kernel_execve | 2215176 | 890408880 |
| fn_panic | 2533108 | 917141278 |

The first timer IRQ preserved saved PC 2721640 through the vector,
do_IRQ, the device callback, tick_handle_periodic, do_timer and
update_process_times. Linux reclaimed 141 pages in
`[4196853, 4299642)`. The earlier image had faulted on the first store
to 4196853 while the page still had read/execute permissions.

The four calls to fs/exec.o's kernel_execve occurred at fetches
890408880, 901907804, 906545360 and 916590203. The UART captured 2,045
octets with SHA-256
`55077471301d56157161db05b767b891e09fce1d60fccc87e9b815d67d4f4df6`.
The final output included these lines.

```text
Run /sbin/init as init process
Run /etc/init as init process
Run /bin/init as init process
Run /bin/sh as init process
Kernel panic - not syncing: No working init found.  Try passing init= option to kernel. See Linux Documentation/admin-guide/init.rst for guidance.
```

The VM returned 3 at 1,100,000,000 fetches in the panic loop.
The initial /dev/console open failed and no userspace process ran.

### Second build

The audit resubmitted all 318 objects to Kbuild, including the 37
additional native providers, and recorded each object's SHA-256.
Kbuild refreshed the version timestamp. The new K3B hash was
`97e9a25672c0ae1155d21b8201558777b70be93c10adf32c412d6262c2a7c132`.
The symbol maps were identical. The second execution reached start_kernel
at fetch 1416, kernel_init at 482608215 and panic at 917196705.
The VM reached its 1,000,000,000 fetch limit. Both UART captures matched
byte for byte after the first line containing the build stamp.

## Historical measurement procedure

Use a local Linux 6.18.67 tree and new work and capture directories.
Build the K3 tools first. At this checkpoint the kernel probe recorded
an independent vmlinux failure in kernel-report.json and returned nonzero.
Confirm prepare and rq-offsets succeeded before building the selected
image. Keep the same configuration and object set.

```sh
python3 linux/scripts/probe-native-kernel.py --config boot_defconfig \
    --upstream "$upstream" --workdir "$work"
```

Prebuild the explicit inputs in parallel. The audit requests the same
targets again from Kbuild and saves their hashes and final link layout.

```sh
python3 linux/scripts/audit-native-link.py --workdir "$work" --list-targets > "$work/targets"
make -C "$work/source" O="$work/out" ARCH=k3 CC="$PWD/tools/k3-linux-cc" \
    LD="$PWD/tools/k3-linux-ld" -j4 -k $(cat "$work/targets")
python3 linux/scripts/audit-native-link.py --workdir "$work" --build --large-image
```

Use absolute paths. Each trace command links the audited inputs and
returns the VM status. Code 3 indicates the observation limit. The
verification requires the actual fetch records and UART output from
both executions of the same image.

```sh
python3 linux/scripts/trace-native-boot.py --workdir "$work" --output "$early" --steps 1650000
python3 linux/scripts/trace-native-boot.py --workdir "$work" --output "$capture" \
    --milestones --steps 1100000000
python3 tests/test_kernel_boot.py "$capture" --entry-trace "$early"
```
