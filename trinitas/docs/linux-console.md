<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas on Linux T27

The initial ramfs uses a single native executable, `/init`. This is a
trusted development console with PID 1 privileges. Anyone with access to
the guest UART can issue commands. There is no login prompt, authentication,
service startup or separate shell process in this profile. Use only trusted
images and input. K3VM is not a host security sandbox.

For a separate shell, process supervision and kctl, use the
[Linux services profile](linux-services.md).

## Build and packaging

From the project root, build the K3 tools and run `make -C trinitas linux-init`.
The build driver invokes k3native, k3cc, k3asm and k3ld. It links the
klibc startup and I/O code, kinit coordinator, ksh parser, kutils applets
and kfetch.
There are no host executables or freestanding test entry points in the link.

- `trinitas/build/linux/init.json` contains the signed T27 cells and load
  parameters for the native executable packager.
- `trinitas/build/linux/init.map.json` contains the relocated user symbols.
  Save it alongside the kernel link map if rebuilding between tests.
- `python3 linux/scripts/make-t27-initramfs.py --workdir "$work"` uses the
  prepared `trinitas_defconfig` work tree. It rebuilds the program and
  configuration tree, emits the native T27X executable as `/init` in the
  T27R archive and produces an init-only assembly input for Kbuild.
  The standalone `trinitas/build/initramfs.cpio` exports configuration only.

The link address is 43,046,721 words (3^16). The first part of the image contains code
and literals and ends at a 729-word page boundary. The final storage object
is all zero at link time. Linux supplies its writable non-executable pages
from the memory extent in the T27X header. A guard page precedes the
downward-growing user stack. The kernel loads each page into the process
address space. File offsets, pointers and I/O lengths use native word cells.

## Handoff and console

Linux passes `argc`, `argv`, `envp` and SP in r0, r1, r2 and r7.
The vector slots contain full-word pointers and a final null. The assembly
entry keeps the Linux stack, calls `tr_linux_start` and enters the existing
`tr_entry_call` runtime. Linux has already opened `/dev/console` and
installed descriptors 0, 1 and 2.

The klibc assembly gateway issues `TRAP #0` with the Linux UAPI number
in r0 and up to three arguments in r1, r2 and r4. A successful call
returns a result in r0. Kernel errors return negative errno values.
The console uses Linux [file operations and system queries](../../Documentation/k3/03-syscall-abi.md)
through this gateway. Startup failure or an
unrecoverable console error returns through the exit trap.
Linux treats loss of PID 1 as fatal.

The kinit console profile requires getpid to return exactly 1. It
acknowledges the actual environment import and initial console writes,
then runs ksh in process. The full service-manager profile retains its
separate mount, spawn and supervision requirements. The console imports
the Linux environment over PATH=/sbin:/bin, HOME=/ and TERM=linux defaults.

The prompt is `ksh$ `. Try these commands on separate lines.

```sh
pid
kfetch
kfetch --full
uname -a
uptime
free -h
CHECK=hello
echo "T27-$CHECK"
false
echo $?
env
ls -p /
cd /etc
pwd
ls -a
cat os-release
cd -
cat /etc/os-release
grep -F root /etc/passwd
wc /etc/group
```

[kfetch](../kfetch/README.md) reports the K3 CPU model, online CPU count,
ABI and Linux statistics. Use `--full` to include the guest timer settings
and memory breakdown. Set NO_COLOR=1 or add `--plain` to omit graphics.

| Command | Linux console behavior |
| --- | --- |
| `uname [-asnrvm]` | System name by default. Combine flags for system, node, release, version and machine in that order. `-a` prints all five. |
| `uptime [-p]` | Guest uptime and the 1, 5 and 15 minute load averages. `-p` shows only elapsed time. |
| `free` | Managed memory and swap in T27 cells. Used equals total minus free. Shared memory and buffers come from sysinfo. |
| `free -k`, `free -m`, `free -h` | Groups of 1024 or 1048576 cells, or adaptive units with one decimal for scaled counts. Each column truncates independently. |

The VM timer counts fetched instructions. Linux uptime advances in guest
time even when a long boot takes much more time on the host.

`cd` changes the working directory of this shell using Linux chdir.
With no operand it uses HOME. `cd -` selects OLDPWD and prints the new
path. The shell refreshes PWD and OLDPWD from physical paths when they
fit in the environment. `pwd` and `pwd -P` always call getcwd.
`ls [-aA1dlp] [--] [path ...]` lists one name per line in filesystem
order. Use `-p` for directory suffixes, `-a` for all entries or `-A`
to exclude only dot and dot-dot. Use `-d` to list the directory itself.
`ls -l` reads statx without following the final symlink. It prints type,
permissions, link count, numeric UID and GID, size in cells, modification
time in UTC and name. The guest clock starts at the Unix epoch in this
profile, so dates in 1970 are expected.

### Files in ramfs

The writable filesystem lives in guest RAM. Restarting the VM restores
the embedded archive. These commands accept `--` before path operands.

| Command | Behavior |
| --- | --- |
| `mkdir [-p] path ...` | Create directories. With `-p`, create missing parents and accept existing directories. |
| `touch [-c] path ...` | Set access and modification times using utimensat. Create missing files unless `-c` is set. |
| `cp source ... destination` | Copy regular files through Linux descriptors. Check device and inode before truncating. Refuse a final output symlink. |
| `mv source ... destination` | Use Linux rename within a filesystem. Multiple sources for cp or mv require a destination directory. |
| `rm [-fd] path ...` | Unlink files. Use `-f` for missing operands or paths and `-d` for empty directories. Recursive removal is unavailable. |

For example, in a fresh guest run these commands one per prompt.

```sh
mkdir /tmp/demo
cp /etc/os-release /tmp/demo/release
touch /tmp/demo/empty
ls -l /tmp/demo
mv /tmp/demo/release /tmp/demo/info
cat /tmp/demo/info
rm /tmp/demo/info /tmp/demo/empty
rm -d /tmp/demo
```

### Console limits

The native kutils frontend also handles true, clear, head and tail. The
shell adds help, assignment, export NAME=value, unset and getpid (also pid).
Each line uses a single environment snapshot for expansion, even across
semicolons. The limit is 2,187 input cells with four commands, twelve
arguments per command, 95 cells per word and eight environment entries.
The console rejects unsupported pipelines and redirection before running
commands. External programs, child creation and job control require more
kernel and shell integration. The `exit` builtin refuses to kill PID 1.

Use K3VM's `--uart-terminal` option for interactive input. It disables
host syscalls and passes characters to the guest as they arrive. ksh
echoes input, accepts CR, LF or CRLF, handles backspace and DEL, and
cancels the current input line on Ctrl-C or Ctrl-D. In a command reading
the terminal, Ctrl-D ends input and Ctrl-C interrupts the command with
status 130. These rules apply only to the console. Files retain their
original character values. Ctrl-] stops the host VM session while PID 1
is still running.

## End-to-end verification

Use the matching K3B, kernel link map and user link map. The test boots a
fresh VM on a PTY, awaits a prompt before generating its challenge,
checks command output separately from input echo and stops the VM using
Ctrl-]. It checks instruction fetches through Linux exec, user entry,
the trap vector, syscall dispatch and user returns. It also checks
that ksh, kutils and kfetch execute in the same nonzero user ASID.
It traces chdir, getcwd, getdents, the ramfs directory iterator and the
Linux queries behind every report, including the K3 hardware query.
File tests use a fresh directory in /tmp. They verify copied text,
timestamps, same-file protection, shorter overwrites, directory deletion
errors and the size and mode of a multi-page copy of /init.
The UART log, sparse fetch trace, exact command and execution summary
are retained under a new output directory.

```sh
python3 tests/test_trinitas_boot.py --image "$capture/selected.k3b" \
    --map "$capture/selected.map.json" \
    --init-map trinitas/build/linux/init.map.json --check-stdin --output "$run"
```
