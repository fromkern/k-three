<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native model and integration boundaries

Trinitas uses the existing t27-word-v1 ABI: each scalar, character and pointer
occupies one logical native word; signed words range symmetrically from
-3812798742493 to3812798742493. Ordinary characters use native nine-trit value
conversion in one word cell. Pointer representation covers all3^27 addresses;
negative encoded pointers are valid. Page size729 is not a binary power-of-two.
The code uses no binary native mask, eight-bit character assumption or narrowed
pointer protocol. Fixed buffers and checked arithmetic make resource limits
explicit. klibc is a minimal native runtime, not a conforming ISO/POSIX libc.

Portable sources live in each component's src directory with no system headers.
Sources named host_main.c and kinit/src/platform/host_process.c use the host's
POSIX ABI and libc and are explicitly excluded from native builds. Native
harnesses are genuine k3cc-generated instructions linked through native K3O;
these are algorithm verification executables, never Linux programs or /init.
No guessed Linux trap wrappers or privileged userspace MMIO are introduced.

The [Linux console profile](linux-console.md) uses a separate native link
with its own assembly entry point and trap gateway. The portable runtime
validates the supplied argument and environment vectors. The Linux build
of klibc binds read and write to the operating system. Standalone fixtures
use explicit test callbacks for stream algorithms and short transfers.

The rootfs configuration export uses external UTF-8 text and newc octet
fields. Its hexadecimal u32 fields, four-octet alignment and permissions
describe that external format. Linux T27 uses full words in its T27R
archive and T27X executable, with native code and data in distinct pages.
The UART converts character cells to external octets in the kernel driver.

The kernel trap vector, VM host services and host reference frontends are
separate execution paths. The Linux console requires a real Linux exec
and user mode, and the PTY test disables VM host syscalls. The [services profile](linux-services.md) adds
a supervised shell and private control channel. The earlier
[handoff audit](kernel-handoff.md) records the original platform gaps.
