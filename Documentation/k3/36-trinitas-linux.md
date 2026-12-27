<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas on Linux 6.18.67

## Build and run

Use the Linux source pinned in `linux/upstream.json`, the host prerequisites
from the [previous boot](35-first-kernel-entry.md) and a new work directory.
The source tree is read-only. Kbuild compiles the selected objects with
the native T27 toolchain, and the link audit verifies all input digests.
The complete upstream `vmlinux` target remains a separate porting project.

```sh
work="$PWD/build/linux-trinitas"
linux/scripts/build-trinitas.sh /path/to/linux-6.18.67 "$work"
make boot-trinitas
```

On subsequent boots just run `make boot-trinitas`. If you chose another
build directory use `make boot-trinitas TRINITAS_WORK="$work"`. The
equivalent direct invocation is

```sh
build/k3vm --control --memory-limit 134217728 --uart-terminal -s 0 "$work/image/selected.k3b"
```

Use a trusted terminal. Anyone with access can issue commands to PID 1.
The UART terminal option disables the host syscall callback and restores
the host terminal on Ctrl-]. That key stops the VM session. It does not
shut down Linux. K3VM is not a host security sandbox.

At the `ksh$ ` prompt, run `kfetch --full` to see the K3 CPU model,
kernel build, guest time, page geometry and memory in T27 cells.
The [console guide](../../trinitas/docs/linux-console.md) covers
directory navigation, long listings, writable ramfs commands, uname,
uptime, free and the text-only report. Files created in the guest
disappear on VM restart.

To repeat the interactive test, keep the two maps with the image. Use a
fresh output directory on each run.

```sh
python3 tests/test_trinitas_boot.py --image "$work/image/selected.k3b" \
    --map "$work/image/selected.map.json" --init-map "$work/image/init.map.json" \
    --output "$work/pty" --check-stdin
```

## Memory accounting

This configuration registers one RAM bank of 3^14 = 4,782,969 T27 cells
at 3^13 in the supervisor's identity map. Each of its 6,561 pages has
729 cells. Linux reports sizes in units of 1,024 native C storage cells.
Integer division gives 4,670 with 889 cells left over. The available
count excludes reservations and changes with the linked kernel.

The `--memory-limit` option instead counts host bytes charged by the
reference MMU. On the measured 64-bit host, the cells alone cost
129,140,163 bytes at 27 host bytes per `bt_word`. Immediately after
provisioning RAM, supervisor registers 23 and 20 reported 129,488,232
bytes in use and a limit of 134,217,728 bytes. The difference between the
word cost and usage is metadata. There were 4,729,496 host bytes left
for later mappings and other VM allocations. Process pages come out of
Linux's registered bank. The user ASID maps those same physical frames.
The budget excludes unrelated host storage such as the image loader's
temporary buffer. Neither count describes the 3^27 logical address space.

## Native records and process entry

The Trinitas build compiles klibc, kinit, ksh, kutils and kfetch into
a single word-addressed executable with a page-aligned boundary between
immutable and mutable storage. Linux's external newc format cannot represent
a full signed T27 instruction in one octet. The built-in T27R archive uses
one cell per value. Files such as `/etc/os-release` use one cell per
source UTF-8 octet. The configuration-only newc export remains separate.

* T27R v1 starts with the four character cells `T27R` and version 1.
  Each record has path length including NUL, Linux mode, file length,
  absolute NUL-terminated path and contents. All lengths count cells.
  The linker places the archive between two exported labels in
  `.init.rodata`. The final label is one past the last cell.
* T27X v1 starts with `T27X`, version 1, base, entry, RX extent, stored
  extent and total in-memory extent, followed by the stored words. The
  latter two extents include the text. Addresses use the signed residue
  of the full T27 pointer. This profile limits images to 729 pages.
* Linux opens `/init` through the VFS. The registered binfmt reads it into
  pages from the Linux allocator and maps them into the new mm's ASID.
  Text is RX, data and zero-fill are RW, and one unmapped page separates
  the image from the 27-page downward stack. Dropping the ASID precedes
  releasing its physical pages. Exec uses Linux's argument pages and
  terminated argv and envp vectors. Entry supplies argc, argv, envp and
  SP in r0, r1, r2 and r7. No host descriptors appear in the guest.

See the [trap ABI](03-syscall-abi.md) and [console profile](../../trinitas/docs/linux-console.md)
for the calling convention and command limits.
