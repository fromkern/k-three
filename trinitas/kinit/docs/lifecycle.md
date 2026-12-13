<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Service lifecycle core

`include/lifecycle.h` describes an allocation-free event/action machine. It
performs no process, clock, signal, filesystem or hardware operations. A platform
adapter supplies real monotonic milliseconds and reports actual spawn, readiness,
signal delivery and child-reaping results. Each service owns its own machine;
there is no global failure state that terminates the manager.

Initialize a validated policy, call `ki_life_start`, and execute the returned
action. A SPAWN action remains pending until `ki_life_spawn_result` supplies a
positive PID or a nonpositive failure result. Report success only after whatever
executable-loading guarantee the adapter offers. SIMPLE transitions to RUNNING
on that acknowledgment; ONESHOT remains STARTING until successful reaping;
NOTIFY requires an authenticated readiness event for the same live PID. A
successful one-shot becomes COMPLETED. A failed one-shot becomes FAILED or
BACKOFF according to policy. Readiness describes the lifecycle contract, not an
independent health probe.

Regular calls to `ki_life_tick` produce restart or timeout actions. TERM and KILL
must be acknowledged with `ki_life_signal_result`, including failed delivery.
A successful signal does not imply process death: the PID remains owned until
`ki_life_reaped` reports it. Failed TERM delivery is recorded and may escalate
after the stop timeout; failed KILL delivery permits another attempt after that
timeout. Successful KILL delivery is not repeated, and the manager keeps waiting
for a real reaping event. A start timeout records failure even if the child later
exits successfully. Startup timeout zero disables the startup deadline; the
shutdown escalation timeout must be positive.

Stopping clears the desired-running state and cancels backoff. If stop races a
pending spawn, the spawn result is still acknowledged and any new child receives
TERM. Shutdown permanently prevents future starts for that machine and suppresses
all automatic restart policies. Ordinary stop allows a subsequent manual start
once the previous child has actually been reaped. Shutdown ordering and required
dependency failure propagation belong to the graph/supervisor, which can call
stop on the corresponding machines in dependency order.

The fixed-window attempt limit includes failed spawns and the initial start.
A restart storm leaves the service FAILED once the limit is reached. It requires
an explicit start request after the window expires. Failed exits increase restart
backoff exponentially, capped at the configured maximum. The failure exponent
saturates at 27; the delay still respects its configured cap. Sustained RUNNING
state for a full rate window resets the exponent. Successful exits do not increase
it. `Restart=always` also restarts successful one-shot/simple completions.

Times and PIDs use signed native words with an explicit nonnegative domain up to
3812798742493. Comparisons use elapsed durations rather than adding deadlines, so
a timer near the T27 maximum cannot overflow. Multiplication is checked against
the backoff cap before doubling. Backward clocks return `KI_LIFE_CLOCK`, and
out-of-domain times return `KI_LIFE_INVALID`; no fake wrapped timestamp is used.
The current interface does not represent monotonic epochs beyond that domain.
Policy initialization rejects invalid modes, invalid ranges and zero rate limits.
No allocation occurs, so service capacity/exhaustion is managed by the caller's
bounded table rather than hidden heap state.

`last_result` records 0 for successful exit, 1 for failed exit, 2 for startup
timeout, 3 for spawn failure and 4 for failed signal delivery. It is a local
summary; the adapter must retain detailed OS errors in its logs. Event functions
return pending action constants or a negative validation/clock error.

Host verification:

    cc -std=c11 -Wall -Wextra -Wpedantic -Werror -Iinclude \
      src/lifecycle.c tests/test_lifecycle.c -o build/test-lifecycle
    ./build/test-lifecycle

The seven host scenario groups cover simple completion, failed spawn/backoff and
rate windows, timeout escalation, readiness and one-shot transitions, stop/spawn
races and signal errors, native-range boundaries and invalid inputs, and capped
restart storms. These are host tests. `tests/native_lifecycle.c` contains a
separate freestanding native vector main returning 42 only if its restart,
timeout, shutdown-race and T27 maximum vectors pass. Native execution evidence
must come from the real compiler/assembler/linker/VM pipeline, never from a host
exit status.
