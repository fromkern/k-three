<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas services on K3 Linux

The `--services` image boots the native T27X `/init` supervisor. Linux starts
kinit as PID 1. It loads the unit graph and starts `/bin/ksh` as a separate
child of PID 1. This is a trusted development console. UART access gives
root privileges. There is no login or multi-user authorization boundary.

## Build and start

From the K-THREE root, use a new directory for the first build.

```sh
linux/scripts/build-trinitas.sh --services /path/to/linux-6.18.67 build/trinity/units
make boot-services
```

For graphics use `make boot-kwm VMLINUX_WORK=build/trinity/units`. At the
guest prompt use `kctl isolate graphical.target`. KWM owns the UART
until it closes. The viewer needs a graphical host session.

The original `--vmlinux` image still uses the in-process console.
`make boot-services` selects a separate image. Neither profile installs
systemd, D-Bus, a host process manager or a binary userspace ABI.

## Try it in ksh

```sh
pid
run pid
kctl status console
kctl list-dependencies graphical.target
kctl enable --now kstatd
cat /run/kstat
kctl freeze kstatd
kctl status kstatd
kctl thaw kstatd
kctl restart kstatd
kctl disable --now kstatd
journalctl -u kstatd
kctl clean kstatd
krun --unit=probe /bin/kbox pid
kctl show probe
```

`exit` ends the shell. kinit reaps it and applies its restart policy.
`kctl halt` requests shutdown of the guest. Ctrl-] interrupts K3VM on
the host. The RAM filesystem and all manager settings last for one boot.

## Commands and limits

`kctl` is a ksh builtin that sends synchronous requests to kinit.
Use one unit per invocation, with a bare service name or the
`.service` suffix. Targets require the `.target` suffix. Control commands
work with file redirection in the parent shell. Pipeline stages and
background jobs cannot use the private channel.

Run `kctl` or `kctl list` to list units. Use `kctl failed` for failures
and `kctl dependencies [UNIT]` to inspect a unit or the default target.
`kctl reload` reloads the manager configuration. `kctl reload UNIT` runs
the unit's reload hook.

The table compares `kctl` with the 76 manager verbs in systemd 262.
Trinitas handles 55 of them within the limits below. Options and output
formats differ from systemd. Use `kctl --help` for the native interface.

| Area | Accepted verbs | Semantics |
| --- | --- | --- |
| Inspect | `list-units`, `list-unit-files`, `status`, `show`, `cat`, `help` | In-memory units, live PID, exit status, launch count and file contents. Help covers the CLI. Use `--failed` to list failures. |
| State | `is-active`, `is-enabled`, `is-failed`, `is-system-running`, `whoami` | Unit queries support `--quiet`. Inactive returns 3 for is-active. PID lookup covers supervised main processes. |
| Processes | `start`, `stop`, `restart`, `try-restart`, `reload`, `reload-or-restart`, `try-reload-or-restart`, `reset-failed` | Reload runs a configured ExecReload command and waits for its exit. Reload-or-restart falls back to restart if no active hook is available. The console is protected from explicit stop. |
| Signals and files | `kill`, `freeze`, `thaw`, `clean` | Send TERM, STOP or CONT to the service process group. Clean removes the stopped kstatd snapshot and temporary file. |
| Policy | `set-property` | One assignment, either `StartLimitBurst=`, `RestartUSec=` or `TimeoutStopUSec=`. Use whole milliseconds expressed in microseconds. Reload restores file policy. |
| Dependencies | `list-dependencies`, `add-wants`, `add-requires` | Runtime graph edits reject cycles. Reload discards these edges. |
| Installation | `enable`, `disable`, `reenable`, `preset`, `preset-all`, `mask`, `unmask`, `link` | Enabled services join multi-user activation. Preset uses the file's Enabled value. Use `--now` with enable, reenable, disable or mask. Link reads a new absolute file path into the runtime catalog. |
| Targets | `get-default`, `set-default`, `default`, `isolate`, `rescue`, `emergency` | Select or enter multi-user, graphical, rescue or emergency mode. Recovery uses the existing root console. |
| Overrides | `edit`, `revert` | Use `kctl edit --full --stdin UNIT < FILE` for a complete in-memory replacement up to 285 cells. Revert restores the installed file. Both operations revalidate the entire graph. The console is protected. |
| Jobs | `list-jobs`, `cancel` | Pending delayed restarts only. Ordinary commands complete synchronously. |
| Environment | `show-environment`, `set-environment`, `unset-environment`, `import-environment` | One variable at a time for subsequent service execs. The control shell has its own environment. |
| Manager | `daemon-reload`, `log-level`, `log-target` | Reload validates the whole catalog before replacement. Levels are debug, info, warning and err. Targets are journal and journal+console. |
| Power | `halt`, `poweroff`, `reboot` | Reverse-order stop, Linux sync and reboot syscall. K3 hardware uses a common stopped state for halt and poweroff. |

Commands requiring missing providers fail explicitly. The 21 unavailable
verbs are grouped here so scripts can check their dependencies.

* Unit kinds and scheduling lack `list-automounts`, `list-paths`,
  `list-sockets`, `list-timers` and `enqueue-marked`.
* Service communication lacks `service-log-level`, `service-log-target`
  and `service-watchdogs`.
* Machine and filesystem management lack `list-machines`, `bind`,
  `mount-image` and `switch-root`.
* Manager or kernel replacement lacks `daemon-reexec`, `exit` as a
  manager verb, `soft-reboot` and `kexec`.
* The platform lacks `sleep`, `suspend`, `hibernate`, `hybrid-sleep`
  and `suspend-then-hibernate` as power operations.

### Other guest utilities

* `journalctl [-b | -u UNIT]` and `kctl logs [UNIT]` read the current
  27-record lifecycle ring. `klog < FILE` submits printable input
  lines up to 95 cells each under the console identity. Ordinary service
  stdout and stderr go to the UART.
* `kanalyze time` reports guest monotonic boot timestamps.
  `kanalyze verify` validates registered files without applying them.
* `krun --unit=NAME /absolute/path [args]` starts a transient service
  with copied argv. Its state remains available through `show` until reboot.
* `khostctl [status|hostname]` reads uname. `ktimectl [status]`
  reports the guest realtime clock and monotonic uptime. The VM clock can
  start at the epoch and does not imply network time synchronization.
* `halt`, `poweroff` and `reboot` also work as direct commands.
  `shutdown [-r|-H|-P|-h] now` accepts immediate operations only.

### Unit format

The catalog in `/etc/kinit/units` lists the service and target paths.
Both the native Trinitas format and a restricted service format are accepted.
The latter derives the service name from the file name. For example,
`sysinfo.service` contains the following.

```ini
[Unit]
Description=Report guest memory
After=basic.target

[Service]
Type=oneshot
ExecStart=/bin/kbox free
Restart=no

[Install]
WantedBy=multi-user.target
```

The accepted sections occur in this order. Unit also accepts Requires
and Wants. Services support one simple, notify or oneshot command and
restart policies no, always and on-failure. Simple and notify services can set one
`ExecReload` command up to 95 cells. It runs in a separate process
group under PID 1 and must finish within the configured start timeout.
Only multi-user.target is supported
for WantedBy. Unsupported directives fail validation. Exec arguments
follow Trinitas quoting rules, with no shell expansion. A successful
oneshot stays active until stopped. Native files additionally expose
millisecond delays and limits. Dependency targets order activation and
do not perform filesystem mounts.

### Service readiness

Simple activation waits for exec. Oneshot activation waits for successful
exit. A Linux-profile `Type=notify` service must additionally publish
readiness. kinit passes a private pipe writer as descriptor 12 and sets
`KINIT_NOTIFY_FD=12`. After initialization the service writes one native
cell with value 1 and closes the descriptor. Only then does kinit report
the service active. EOF, malformed replies and timeout fail the start.
The protocol uses T27 cells and has no systemd notification socket.

The included `kstatd.service` publishes its first `/run/kstat` snapshot
by rename before notifying kinit. A successful start therefore makes the
snapshot available to the very next command. The service replaces it
once per guest second.

### Linux contract

The manager uses up to 21 units, 16 environment variables and one
outstanding six-argument request. Each argument occupies 96 T27 cells
including its terminator. Replies carry status, length and up to 6558
text cells. Only the console inherits descriptors 10 and 11, backed by
two Linux pipes. Forked job stages close both. The transport is a private
capability for the trusted root console. The standalone host K1 codec
and its peer checks remain separate.

PID 1 assigns process groups and delegates UART control using
`K3_TIOCSOWNER` before releasing the child launch gate. Linux verifies
the direct child, session and group leader and retains a PID reference.
The shell drains key bursts in batches of up to 81 cells. The delegated
UART stops a read on CR, LF, interrupt or EOF, leaving later data for the
next foreground consumer. A close-on-exec pipe returns launch errors. The manager polls waitpid,
uses the guest monotonic clock for restart policy, and reaps adopted
children. Keep services in the foreground. Supervision tracks the main
PID and process group, with no cgroups or daemon PID files.

### Verification

```sh
python3 tests/test_trinitas_services.py --workdir build/trinity/units \
    --output build/validation/service-boot
python3 tests/test_trinitas_services.py --workdir build/trinity/units \
    --overrides --output build/validation/service-overrides
```

Use a fresh output directory. The test records the image hash, symbol
addresses, guest UART and fetch trace. It checks the Linux handoff,
supervision, IPC, service execution, denial paths, restart and Linux halt.
The tests also exercise burst input, CRLF, editing, interrupt and EOF
delivery. The overrides run verifies a successful reload with an unchanged
main PID, rejected edits, restoration of the installed unit and cleanup.
Both tests keep the 4,000,000,000-step and 600-second limits.
