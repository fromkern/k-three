<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Bounded logging core

`ki_log_init` initializes a fixed ring of 27 records with no heap dependency.
Each record stores a caller-supplied monotonic millisecond timestamp, severity,
service label of at most 47 characters and message of at most 161 characters.
Labels and messages must be printable ASCII, preventing line-feed and terminal
control injection. Severity is debug (0), info (1), warning (2), error (3).
The threshold filters lower severities. Core output uses plain text; terminal
colors are not implemented.

A timestamp must be nonnegative, nondecreasing and no greater than the native
T27 signed maximum 3812798742493. Filtering still advances the timestamp guard.
The core never reads MMIO or invents elapsed time. Linux integration must supply
an actual monotonic clock result and report clock acquisition failures through
an early console path without a fabricated timestamp. The host and guest tests
supply controlled times for policy verification.

On overflow the oldest record is evicted and a saturating dropped-record count
increments. `ki_log_get` accesses oldest-first ordinals and rejects invalid
indices. Returned pointers remain valid only until a subsequent write replaces
the record. Single-threaded event-loop ownership is required; no locking or
signal-handler access is provided.

`ki_log_attach` optionally installs a sink callback after the platform has
successfully opened/prepared writable storage. The caller must prepare an empty
sink and enforce the retained-file count or total disk bound. Attaching resets
the core's current-segment character count. The callback receives an operation:
write one complete line atomically (return the exact supplied length), or rotate
(return zero on success). A negative result means failure. Partial write results
are treated as failure; callback implementations must handle short writes and
interruption before reporting completion, and recover any partial filesystem
record themselves. The callback is invoked synchronously and must not reenter
the logger.

The core requests rotation before a line would exceed the configured segment
limit. It resets the segment count only after acknowledged rotation and adds
length only after an acknowledged complete write. An oversized record fails
without requesting rotation. A sink failure returns -2 while preserving the
in-memory record. Zero means a record was stored and any attached sink completed;
one means filtered; -1 means invalid input. No sink is attached by default, and
no persistent logging is claimed by the standalone core. Platform file opening,
retained-file rotation, console recovery and per-process output capture remain
integration work. Service attribution is supplied by the supervisor and is not
a proof that a child's printed service name is authentic.

Limits use character cells in the native ABI, not binary byte assumptions.
When a platform serializes to an external byte-oriented file, it must account
for the explicit encoding and enforce its actual byte/disk budget as well.
