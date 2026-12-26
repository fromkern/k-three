<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas ksh

`src/parser.c` and `include/ksh.h` implement an allocation-free native T27 shell
parser and bounded environment. They require no libc, privileged MMIO or guessed
Linux syscall numbers. The native parser is independent from `src/host_main.c`,
which is an explicitly host POSIX execution reference.

Supported core syntax: words, single/double quotes, backslash escapes, `$NAME`,
`${NAME}`, `$?`, pipelines, semicolon/newline lists, comments at word boundaries,
and `<`, `>`, `>>`, `2>` redirections. Expansion returns one scalar word; there is
no implicit field splitting, pathname globbing or command substitution. Empty
quoted words remain arguments. Literal wildcard characters remain literal.
Repeated redirections, missing pipeline commands, unsupported operators, malformed
quotes/expansions and all capacity violations return useful position diagnostics.

A plan holds four commands, each with twelve arguments of at most95 characters.
The environment has eight entries, keys of at most31 characters and values of at
most728 characters. These are resource limits, not architecture address limits.
The values accommodate the long PATH used on the development host while keeping
each compiler array below its current6561-cell object capacity. Only active
fields are initialized; unused table contents must not be serialized or inspected.
No binary masks or power-of-two alignment are used. Native status expansion accepts
nonnegative signed T27 values through3812798742493 without host-int narrowing.

The host shell supports `ksh -c SCRIPT`, `ksh FILE`, stdin scripts and an interactive
console. It executes real fork/execve/pipe/dup2/open/waitpid operations. Pipelines
run concurrently, descriptors are closed, and every spawned child is reaped.
Commands use the managed PATH, without passing command strings to a host shell.
Redirects override pipeline descriptors in command order. Standalone builtins
restore descriptors after use. Pipeline builtins run in child processes.

Builtins: `cd`, `pwd`, `export`, `unset`, `exit`, `true`, `false`, `help` and
standalone `NAME=value` assignment. `export NAME=value` sets a value;
`export NAME` exports the current value or an empty value if unset. All managed
variables are inherited by child processes, so there is no distinct local versus
exported variable class yet. At host startup only PATH/HOME/TERM/USER are imported;
oversized values fail explicitly. The host POSIX wait/exit encoding is an explicit
external interoperability boundary, separate from native parser word arithmetic.

Top-level list items expand after earlier items execute, so
`export X=hello; echo "$X"` observes the updated environment. The parser API alone
uses one immutable environment snapshot. A script is limited to8192 characters;
an oversized or NUL-containing script is rejected. Interactive input is line-based;
multiline interactive continuation and editing/history are not implemented.

Not implemented: `&&`, `||`, background jobs/job control, fd duplication syntax,
here-documents, command/arithmetic substitution, shell functions, conditionals,
loops, positional parameters, local variables, globbing and POSIX field splitting.
Signal handling keeps the host shell alive on Ctrl-C. Children restore standard
signal dispositions. The separate [Linux console](../../docs/linux-console.md)
uses this parser inside PID 1 and dispatches native kutils applets in process.
It has no external command or pipeline execution. Host callbacks and VM host
I/O are not a sandbox.

Verification inputs: `tests/test_parser.c`, `tests/native_parser.c`, and
`tests/test_host.py PATH-TO-HOST-KSH`. The Python test uses host commands only to
verify real exec/pipes/redirection behavior and is not a native runtime dependency.
