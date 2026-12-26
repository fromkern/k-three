<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native utility application entry

`ku_app` is a functional allocation-free utility frontend compiled by the native
T27 compiler. It consumes caller-provided argc/argv/envp through the existing
compiler C ABI, accepts a caller-owned stream workspace and performs all OS I/O
through explicit callbacks. This is a userspace application interface; it does
not specify a Linux syscall convention or initial stack and contains no trap,
privileged MMIO or host libc call.

Implemented applets: true, false, echo [-n], clear, env, cat, head/tail -n COUNT,
literal grep [-F] PATTERN and wc. It accepts command-name argv[0] (including an
absolute path) or kutils APPLET invocation. Env lists supplied environment values;
assignments/command execution and the remaining OS-dependent applets explicitly
report unavailable. Wc prints newline, word and character counts per input.
Readiness for C entry is not a claim that a Linux loader can start the image.

Descriptors0/1/2 are supplied by the platform as its real stdin/stdout/stderr.
Native character-cell read/write use klibc's callback wrappers, including checked
short-write completion. Optional paired open_input/close_input callbacks provide
actual filenames; '-' uses stdin and is never closed. Every successfully opened
input is closed even after a stream error. Missing callbacks return unavailable,
failed callbacks return failure, and failed close cannot be reported as success.
No descriptor table, filesystem, file data or environment is fabricated.

All pointer values retain native width. Arguments and environment strings are
bounded to728 characters; at most32 arguments and32 environment entries are
accepted. The caller owns valid NUL-terminated pointer vectors and buffers.
Startup validation rejects missing/oversized entries and extra argv elements.
The existing729-character grep-line and4374-character tail limits remain.

Exit statuses:0 success,1 false/no-match/operation failure,2 invalid arguments or
grep error,3 unavailable frontend/adapter. Diagnostics are best-effort actual
writes to descriptor2; inability to emit a diagnostic does not turn an error
into success. This is a documented minimal option subset, not full POSIX/GNU
compatibility. The [Linux console](../docs/linux-console.md) supplies a
read-only filesystem adapter and native descriptor I/O via klibc.

`tests/test_app.c` checks dispatch, argc/envp, deliberately short transfers,
stream selection, T27 count overflow, open/read/write/close failures and missing
adapters. `tests/native_app.c` executes the same real frontend through supplied
in-memory streams, returns42 on successful assertions, and is separately linked
with app.c, text.c, klibc string.c and io.c. These are standalone native VM tests,
not native Linux execution or a bootable rootfs payload.

kutils_entry.h and src/program.c connect this frontend to tr_entry_call through
ku_program, preserving the runtime's actual argc/argv/envp and separate status.
The combined native program fixture exercises echo through deliberately short
writes, false status1 and unavailable stdin status3. It links the actual runtime,
entry layer, dispatcher and stream code as native T27 instructions. It is not a
Linux loader or installed /bin/kutils; no unknown syscall is called.
