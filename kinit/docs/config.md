<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Configuration and dependency transactions

The allocation-free parser consumes an explicitly sized string of at most 8192
C character units. It rejects embedded NULs, control characters, lines of 512
characters or longer, unknown directives, repeated directives or sections, invalid
values and exhausted capacities. Errors contain the source line, category and
plain-text diagnostic. A failed parse leaves a partially initialized destination;
callers must discard it. The caller supplies the filename in its diagnostic.

Each unit has one `[Service]` or `[Target]` section. `Name` is required and permits
ASCII letters, digits, `-`, `_` and `.` (47 characters maximum). An executable
service also requires `Exec`. `Type` accepts `simple`, `oneshot`, or `target`;
`[Target]` implies `target` and cannot become another type. Targets reject Exec
and Restart. No shell interprets Exec. It becomes at most 12 arguments, each at
most 63 characters; argument zero must be an absolute path. Single/double quotes
group arguments, empty quoted arguments are preserved and backslash quotes the
following character. Shell operators are literal arguments, not control syntax.
The complete Exec string has at most 255 characters.

`Enabled=true|false` selects automatic startup roots. Absence stores -1
(unspecified), false stores zero and true stores +1. This preserves the difference
between inherited/default selection and an explicit choice; it does not compress
the service lifecycle into three states. A selected Requires/Wants dependency
can still pull an explicitly disabled unit, as can an explicit start request.

`Restart=no|on-failure|always` defaults to no. `RestartDelay` (1000),
`RestartLimit` (5), `RestartWindow` (10000), `StartTimeout` (30000) and
`StopTimeout` (10000) are nonnegative decimal integers in the native signed T27
range, maximum 3812798742493. Delay/window/timeout units are milliseconds;
RestartLimit is a count. Limit and window must be positive. A zero timeout or
delay is a value interpreted by the lifecycle engine, not omitted configuration.

`After`, `Requires` and `Wants` are whitespace-separated unit names, at most eight
each. Empty lists and repeated names within one list are rejected. Requires
pulls and orders required units; a missing required unit rejects the transaction.
Wants pulls and orders existing optional units; missing optional units are ignored.
After orders units already selected and does not pull them. Missing After units
are ignored. Required runtime failure propagation belongs to the supervisor.

`ki_order` validates unique unit names and computes the dependency closure for
an explicit root, or for all Enabled=true roots when root is NULL. It emits
indexes in deterministic lexicographic order among simultaneously available
units. Ordering cycles in the selected closure reject the transaction and set
its output count to zero. Unselected cycles cannot block an unrelated transaction.
`ki_shutdown_order` reverses a successful startup ordering. Units not in that
transaction require their own dependency transaction before shutdown.

The registry capacity is 32 units. No heap allocation or binary bit masks appear
in parser or graph code. Native builds use ordinary native character/word storage;
host test byte sizes are not a native ABI contract. The graph workspace is a
bounded 32-by-32 scalar adjacency matrix.

The supplied services and targets are configuration examples. They do not claim
the executable paths or filesystems exist and are not installed automatically.

Unit names have at most 47 characters and cannot begin with dot or hyphen; the IPC and logging attribution limits match. RestartLimit is 1..1000000 and StopTimeout must be positive. Only live fields are initialized, so unused storage must not be serialized or inspected.
