<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas on Linux 6.18.67

## Full Kbuild image

Use the [Linux build guide](../../linux/README.md#build-and-boot) for
host prerequisites and source verification. Choose a new work directory.
The build applies the K3 patches in a separate source tree. It uses the
UP NOMMU `trinitas_defconfig`, with a built-in T27R archive and no loadable
modules. GNU ar reads thin archives and GNU objcopy extracts ELF metadata.
The T27 tools compile the guest code, resolve relocations and lay out RAM.

```sh
work="$PWD/build/trinity/final"
linux/scripts/build-trinitas.sh --vmlinux /path/to/linux-6.18.67 "$work"
make boot-vmlinux
```

For later sessions run `make boot-vmlinux` directly. Set
`VMLINUX_WORK="$work"` on the make command line for another build directory.
The build produces `out/vmlinux`, `out/System.map` and `out/vmlinux.k3b`.
K3VM loads the K3B packed from the ELF load segments, including zero-filled
BSS. To repack an existing link and regenerate the tracing map, run

```sh
python3 tools/k3vmlinux.py "$work/out/vmlinux" -o "$work/out/vmlinux.k3b" \
    --map "$work/out/vmlinux.map.json"
```

Kbuild runs modpost on a built-in ELF64 relocatable object. Its relocation
offsets and addends use octets. The final link reads the original native
objects again. The K3 executable ELF uses eight octets per T27 cell, with
an ABI note and K3 flags under `EM_NONE`. Both maps use native cell addresses.
Module device tables and a general module loader remain unsupported.

The console test checks the kernel PCs against `System.map`, reproduces
the K3B from the ELF, then traces the guest through `start_kernel`,
the first user instruction and the PID 1 console. The process test
checks ASID transitions, exec errors, pipe traffic and child reaping.
Use a new output directory for each capture.

```sh
python3 tests/test_linux_syscalls.py --workdir "$work"
python3 tests/test_trinitas_boot.py --vmlinux "$work/out/vmlinux" \
    --image "$work/out/vmlinux.k3b" --map "$work/out/vmlinux.map.json" \
    --init-map "$work/out/init.map.json" --output "$work/pty" --check-stdin
python3 tests/test_linux_processes.py --out "$work/out" --output "$work/processes"
python3 tests/test_linux_processes.py --out "$work/out" --output "$work/jobs" --jobs
python3 tests/test_linux_processes.py --out "$work/out" --output "$work/redirect" --redirect
```

## Verified execution

The following measurements come from the full Kbuild development image
at [cac8dbb](https://github.com/fromkern/k-three/commit/cac8dbb338def88baae17fd2dd52dcc72d4337ec)
with the native patches through 0432. The linked image occupies 2,917,918
cells. Its packed K3B SHA-256 was
`53e036a0618cb3ffae4ce094e539419d3d02069ecc68cfef5cdf548736c83b6a`.
Build metadata and layout can change on rebuild. Use the maps from the
same build as the running image.

The console test recorded these first instruction fetches. PCs are
decimal cell addresses. The user entry comes from `init.map.json`.

| Execution point | Mode | ASID | PC | Fetch number |
|---|---|---:|---:|---:|
| `start` | kernel | 0 | 1594323 | 1 |
| `fn_start_kernel` | kernel | 0 | 4305320 | 1416 |
| `fn_kernel_execve` | kernel | 0 | 2289815 | 1080671471 |
| `/init` entry | user | 1 | 43046721 | 1173252437 |
| `fn_sys_getpid` | kernel | 0 | 1784832 | 1173259611 |
| `fn_ksh_console_run` | user | 1 | 43066225 | 1173770998 |

The UART capture includes this exchange.

```text
Run /init as init process
Trinitas kinit (PID 1)
ksh$ pid
1
```

The console test also sent a fresh challenge over stdin and checked the
response. Separate runs of the same image verified child reaping, a
failed exec, foreground and background pipelines, Ctrl-Z and Ctrl-C.
The redirect run traced 41 opens, 29 `dup` calls, 75 `dup3` calls and
nine child releases. Each run writes `execution.json`, `instructions.log`
and `guest.stdout` in its capture directory.

The [syscall audit](../../tests/test_linux_syscalls.py) found 81 routes
among 87 declared selectors and 73 distinct strong syscall targets.
These counts describe linkage. The guest tests exercise a subset.
`mbind`, `get_mempolicy`, `set_mempolicy`, `ioprio_get`, `ioprio_set` and
`k3_entropy` return `-ENOSYS` in this configuration. See the
[process ABI](03-syscall-abi.md#process-abi-in-the-t27x-profile) for details.

## Selected-object image

The earlier development path builds a selected set of objects and audits
their input digests. It writes its own image and maps in a separate directory.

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

To test this image, keep the two maps with it and use a fresh output directory.

```sh
python3 tests/test_trinitas_boot.py --image "$work/image/selected.k3b" \
    --map "$work/image/selected.map.json" --init-map "$work/image/init.map.json" \
    --output "$work/pty" --check-stdin
```

## Console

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

## Processes and job control

In the full Kbuild profile, ordinary standalone builtins run inside PID 1.
Use `run` to execute a separate T27X program. Pipelines and background
commands get private processes, even for builtins such as `cd` and `pwd`.
The profile applies [the console changes](../../linux/user/ksh-jobs.patch)
to build-directory copies of the Trinitas sources.

```sh
pid
run pid
run id
run echo hello
run /bin/kbox cat /etc/os-release
run false
echo $?
echo hello | grep hello | cat
cat /etc/os-release | grep NAME
```

The [KWM](37-framebuffer-kwm.md) command starts `/bin/kwm` in a child
process. Other bare applet names following `run` select `/bin/kbox`. Absolute paths
and paths starting with a dot go directly to execve. The parent waits for
the requested PID and reports the exit code in `$?`. A single foreground
command normally reports exec failure over a close-on-exec pipe. With
`2>`, inside a pipeline or in the background, the child writes the
diagnostic to its own standard error. The shell returns 127 for a missing
executable and 126 for other exec errors.

The shell starts all stages before waiting. Each pipeline gets a Linux
process group. Every stage is a child of PID 1. The shell connects
descriptors with `pipe` and `dup3`, closes its unused ends, and releases
the children after assigning the group and transferring the UART. The
last stage determines `$?`. The older `run pipe echo hello -- cat` form
still works inside kbox.

For an interactive example, run the following commands in a new session.

```sh
pause | cat &
jobs
kill -STOP %1
bg %1
fg %1
```

Press Ctrl-Z to stop the foreground group and return to the prompt.
Then use `bg` to continue it in the background and `kill %1` to terminate
the group. Ctrl-C interrupts a foreground job. Ctrl-] stops the entire VM.

* `jobs` lists the job number, state, process group ID and command.
  The shell collects child events at command boundaries. A finished
  background job is reported once as `Done` on listing or slot reuse.
* `fg` and `bg` accept a job number with or without `%` and default to
  the current job. A background group attempting a UART read stops.
  Use `fg` to give it input. Ctrl-D ends a foreground console read.
* `kill %1` targets the entire group. `kill 18` targets PID 18. The
  default signal is TERM. Use a signal number or HUP, INT, QUIT, KILL,
  TERM, STOP, CONT or TSTP. Use STOP for PID 1 children as explained in
  the [UART ABI](03-syscall-abi.md). `$!` is the PID of the last stage
  of the most recent background job. Expansions use the input line's
  initial environment, so query it on the following line.
* `pause` waits for a signal. `sleep N` uses Linux nanosleep with an
  integer number of guest seconds. The VM clock follows instruction
  execution. Guest seconds can take much longer than wall-clock seconds.
* The shell keeps eight job slots and accepts four commands per parsed
  line. Quotes and escapes protect literal `|` and `&`. Conditional
  lists and job builtins inside pipelines are unsupported.
  The console uses the raw UART driver without a general TTY layer.

## File redirection

```sh
echo first > lines
echo second >> lines
cat < lines | grep second > matches
run /missing 2> errors
cat < lines | grep first >> matches 2> background-errors &
jobs
```

`<` opens an existing file as standard input. `>` and `2>` create or
truncate the file for standard output and standard error respectively.
`>>` creates or appends to the output file. File creation requests mode
0666 subject to the Linux umask. Quote names containing spaces.

The shell connects pipes first, then opens files from left to right for
each command. In `echo hi > file | cat`, the text goes to `file` and
`cat` sees end of input. In `echo hi > a > b`, both files are created
or truncated and only `b` receives the text. A failed open skips the
command and any remaining redirects. Earlier filesystem changes persist.

Standalone builtins keep their shell state. The console restores its
descriptors even on error. Files and pipes bypass interactive character
conversion. Each stage accepts up to 12 redirects. Here-documents,
descriptor duplication syntax and `2>>` are unsupported.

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

The console build compiles klibc, kinit, ksh, kutils and kfetch into
a word-addressed executable with a page-aligned boundary between
immutable and mutable storage. The full profile also links a separate
command executable and the KWM desktop at the same virtual base in separate
address spaces. The process builder writes the objects and maps below
the kernel work directory. Linux's external
newc format cannot represent a full signed T27 instruction in one octet.
The built-in T27R archive uses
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
