<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kutils and kfetch

For the [native Linux console](../docs/linux-console.md), `src/system.c`
implements uname, uptime and free and shares formatting with kfetch.
The shell provides cd, pwd, ls, mkdir, touch, rm, cp and mv using Linux VFS
calls. The host options below apply to the separate POSIX reference adapter.

`kutils` is a multicall utility implementation. Its portable character-stream
core (`include/kutils.h`, `src/text.c`) has no libc or OS dependency and supports
cat, head, tail, literal substring grep and wc through supplied I/O callbacks.
Character counts are native character cells; at the explicit host adapter
boundary each file octet maps to one character. Counters/count parsing use the
nonnegative T27 domain and reject overflow. No native binary masks or byte-size
assumptions are used by the portable core.

The host POSIX adapter adds actual filesystem and kernel operations for ls,
pwd, mkdir, rm, cp, mv, touch, env, uname, sleep, clear, true, false and echo.
It is a host reference executable, not a Linux T27 executable. It propagates
read, write, open, close and other operation failures and does not execute
arbitrary strings through a shell. The multicall executable is invoked as
`kutils COMMAND ARGS...` or through command-name links.

Implemented option subset: echo -n; ls -a; head/tail -n COUNT; grep [-F] PATTERN;
rm -f; uname -a. Grep uses literal matching, not regular expressions. Its exit
statuses are0 match,1 no match,2 error. Other commands use0 success and nonzero
failure. Wc prints newline, word and character counts per input; it does not
aggregate multiple files. Cat/filter inputs default to stdin and '-' names stdin.
Unknown or unsupported options are not promised to have GNU compatibility.

Bounded grep rejects a line exceeding729 characters. Tail retains a bounded
4374-character ring and rejects a requested suffix that exceeds retained complete
lines; it never silently reports a truncated leading line. Head and cat stream
without a whole-file allocation. Native VM tests exercise only supplied in-memory
streams; real filesystem/process/clock calls require a future native adapter.

Rm removes files/symlinks, not directories or recursive trees. Mkdir does not
create missing parents. Cp copies regular file contents, rejects same-inode
copies, and checks I/O errors; it does not preserve metadata, follow directory
trees, atomically publish, or provide race-free security guarantees. Mv uses
rename and honestly fails across unsupported filesystem boundaries. Touch creates
without truncating and updates actual timestamps. Env currently lists inherited
environment only. Sleep accepts integral nonnegative seconds. Uname reads the
real host kernel. ANSI clear writes a terminal control sequence, never MMIO.
These host tools are intended for trusted reference fixtures and ordinary files.

`kfetch/src/host_main.c` reports actual uname fields, /proc/uptime,
/proc/loadavg and sysconf physical page queries. Host page units are explicitly
labelled octets. Missing information reports failure; no constant hardware,
version, memory, uptime or distribution values substitute for kernel queries.
The [native kfetch command](../kfetch/README.md) runs inside the Linux ksh
console and reads guest uname, sysinfo, getpid and /etc/os-release.

Host tests: build the multicall and kfetch with C11 warnings as errors, compile
`tests/test_text.c` with `src/text.c`, then run
`python3 kutils/tests/test_host.py build/host/kutils build/host/kfetch` from
Trinitas. Mutable fixtures live in a private temporary directory. The native
harness is `tests/native_utils.c` and returns42 only if its algorithm vectors pass.
