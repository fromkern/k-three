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

### Startup time

Normal launches use K3VM's cached interpreter. Rebuild just the host VM
with `make build/k3vm` if the services image is already built. Full
instruction tracing and `--trace-pc` use the single-step interpreter and
take longer. The separate T27FS v2 upgrade requires both a current VM
and a current services kernel.

To time a boot, run `python3 tests/bench_linux_boot.py --runs 3`. Each
sample starts a new process with a fresh temporary disk and stops the
clock when the first `ksh$` prompt arrives. The test then requests
`kctl halt` and checks for a clean stop. The instruction count includes
shutdown. Timing includes loading the image and preparing the disk.
The benchmark leaves `k-three.k3d` alone.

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
the host.

## Persistent storage

`make boot-services` creates or opens `k-three.k3d` in the repository
root. The graphical launcher uses the same disk when pointed at the
services build. Use one VM per disk. Select another image with
`SERVICES_DISK=/path/to/work.k3d` or set `SERVICES_DISK=` to run
entirely in RAM. On the first mount, the current services kernel
automatically upgrades a valid v1 volume. **Stop the VM and back up
the disk first** if you need to retain v1 compatibility. Check for
`T27FS: mounted /data (6561 sectors of 64 cells, v2)` during boot
and verify `pwd` prints `/data` before saving anything.

```sh
mkdir notes
echo hello > notes/message
cp /bin/kbox /data/native
kctl enable kstatd
kctl halt
```

Start the same launcher again. Check `cat notes/message` and
`kctl status kstatd`. Use `kctl disable --now kstatd` to undo the
autostart. The disk has 243 file and directory slots and 397,696 data
cells, including the settings file. See the [format and limits](../../Documentation/k3/38-t27fs.md).

Run `/data/native pid` or `./native id` from `/data`. Use a fresh
destination for the copy to preserve execute permission. An executable
T27X file can also be the command in a unit, for example
`ExecStart=/data/native kstatd`. Keep that file present while the unit
is enabled. Disk programs run with the same privileges as their caller.

* kinit saves enablement, masks, the default target, edited units,
  lifecycle properties, manager log level and destination, and the
  global watchdog switch. It restores the catalog before activation.
  For persistent links use a canonical absolute path under `/data/`
  and retain that file. The unit graph must still validate on boot.
* Other paths, including `/tmp` and `/run`, are in RAM. The journal,
  live per-daemon logging, temporary links, runtime dependency edges,
  environment, transient units and marked actions do not survive a cold boot.
* Reserve `/data/.kinit` and `/data/.kinit.new` for PID 1. A save needs
  room for a second copy and a spare slot. kinit writes a versioned
  record of up to 6,560 cells and renames it over the previous copy.
  The control command reports a failed save before applying `--now`.
  Activation failure after a successful save can leave a unit enabled.
* If the saved configuration cannot be read or validated, kinit warns,
  loads only the installed units and blocks updates to the damaged file.
  Restore a missing linked unit or move `.kinit` aside and reboot to
  return to the installed defaults. Keep a backup of the stopped VM's disk.

## Commands and limits

`kctl` is a ksh builtin that sends synchronous requests to kinit.
Use one unit per invocation, with a bare service name or the
`.service` suffix. Other unit types require their full suffix. Control commands
work with file redirection in the parent shell. Pipeline stages and
background jobs cannot use the private channel.

Run `kctl` or `kctl list` to list units. Use `kctl failed` for failures
and `kctl dependencies [UNIT]` to inspect a unit or the default target.
`kctl reload` reloads the manager configuration. `kctl reload UNIT` runs
the unit's reload hook.

The table compares `kctl` with the 76 manager verbs in systemd 262.
Trinitas handles 65 of them within the limits below. Options and output
formats differ from systemd. Use `kctl --help` for the native interface.

| Area | Accepted verbs | Semantics |
| --- | --- | --- |
| Inspect | `list-units`, `list-unit-files`, `status`, `show`, `cat`, `help` | In-memory units, live PID, exit status, launch count and file contents. Help covers the CLI. Use `--failed` to list failures. |
| State | `is-active`, `is-enabled`, `is-failed`, `is-system-running`, `whoami` | Unit queries support `--quiet`. Inactive returns 3 for is-active. PID lookup covers supervised main processes. |
| Processes | `start`, `stop`, `restart`, `try-restart`, `reload`, `reload-or-restart`, `try-reload-or-restart`, `reset-failed` | Reload runs a configured ExecReload command and waits for its exit. Reload-or-restart falls back to restart if no active hook is available. The console is protected from explicit stop. |
| Signals and files | `kill`, `freeze`, `thaw`, `clean` | Send TERM, STOP or CONT to the service process group. Freeze and thaw wait for the leader to change state. Clean removes the stopped kstatd snapshot and temporary file. |
| Policy | `set-property` | One assignment from `StartLimitBurst=`, `RestartUSec=`, `TimeoutStopUSec=`, `WatchdogUSec=` or `Markers=`. Use whole milliseconds expressed in microseconds. Reload restores file policy. |
| Dependencies | `list-dependencies`, `add-wants`, `add-requires` | Runtime graph edits reject cycles. Reload discards these edges. |
| Installation | `enable`, `disable`, `reenable`, `preset`, `preset-all`, `mask`, `unmask`, `link` | Enabled services join multi-user activation. Preset uses the file's Enabled value. Use `--now` with enable, reenable, disable or mask. Links under `/data/` survive reboot on a persistent disk. |
| Targets | `get-default`, `set-default`, `default`, `isolate`, `rescue`, `emergency` | Select or enter multi-user, graphical, rescue or emergency mode. Recovery uses the existing root console. |
| Overrides | `edit`, `revert` | Use `kctl edit --full --stdin UNIT < FILE` for a complete replacement up to 285 cells. Revert restores the installed file. Both operations revalidate the entire graph. The console is protected. |
| Jobs | `list-jobs`, `cancel`, `enqueue-marked` | List and cancel pending delayed restarts. Apply marked operations synchronously in dependency order. |
| Activation | `list-timers`, `list-paths` | Show active triggers, their conditions and destination services. Add `--all` to include inactive and failed triggers. |
| Machine | `list-machines` | Report the guest node, architecture, manager state and unit counts. Only the local machine exists in this profile. |
| Daemons | `service-log-level`, `service-log-target`, `service-watchdogs` | Query or change a cooperating daemon's logging and enable or disable manager supervision of heartbeats. |
| Environment | `show-environment`, `set-environment`, `unset-environment`, `import-environment` | One variable at a time for subsequent service execs. The control shell has its own environment. |
| Manager | `daemon-reload`, `daemon-reexec`, `log-level`, `log-target` | Reload validates the whole catalog before replacement. Levels are debug, info, warning and err. Targets are journal and journal+console. |
| Power | `halt`, `poweroff`, `reboot`, `exit`, `soft-reboot` | Stop in reverse order and sync. System-manager `exit` requests poweroff. Linux can fall back to halt. Soft reboot replaces userspace only. |

The remaining 11 operations return errors. This kernel profile lacks
automount and socket activation (`list-automounts`, `list-sockets`),
the mount and root management interfaces (`bind`, `mount-image`,
`switch-root`), kernel replacement (`kexec`) and platform sleep or
hibernation (`sleep`, `suspend`, `hibernate`, `hybrid-sleep`,
`suspend-then-hibernate`).

### Marked jobs and manager replacement

```sh
kctl set-property kstatd Markers=needs-start
kctl show kstatd
kctl enqueue-marked
kctl service-log-level kstatd warning
kctl service-log-target kstatd journal
kctl daemon-reexec
kctl status kstatd
```

A service can have one marker. An empty `Markers=` clears it.
Stops (`needs-stop`) run in reverse dependency order, then starts
(`needs-start`), restarts (`needs-restart`) and reloads (`needs-reload`)
run in forward order. Restart and reload skip inactive services. Reload
falls back to restart if no hook exists. A failed operation stops the
batch and leaves its marker and unattempted markers in place.

`daemon-reexec` reexecutes the same T27X `/init` as PID 1. A forked
writer transfers native state over a private pipe. The new image restores
supervision, control descriptors, the journal and runtime configuration
before acknowledging the command. This snapshot is specific to that build.
`soft-reboot` instead stops services, kills remaining userspace jobs,
reaps children and starts a fresh `/init` on the current kernel and ramfs.
Plain shell `exit` still ends only the shell.

### Timer and path activation

```sh
echo '[Timer]' > /tmp/uptime.timer
echo OnActiveSec=2s >> /tmp/uptime.timer
kctl link /tmp/uptime.timer
kctl start uptime.timer
kctl list-timers

echo '[Path]' > /tmp/sysinfo.path
echo PathExists=/tmp/ready >> /tmp/sysinfo.path
kctl link /tmp/sysinfo.path
kctl start sysinfo.path
touch /tmp/ready
kctl list-paths
```

Use one section and one condition per file. The default destination is
the service with the same stem. Set `Unit=NAME.service` to select another
registered service. The control console cannot be a destination.
`OnActiveSec` accepts positive integer seconds, optionally suffixed with
`s`, or integer milliseconds with `ms`. Timers use the guest monotonic
clock and remain elapsed until restarted. `PathExists` takes an absolute
path. kinit checks it at activation and polls with statx at intervals of
at least 100 guest ms. Later activations require an observed disappearance
and reappearance. A short-lived file may escape detection. Stop a trigger
before changing its condition. Starting an already active service is
idempotent, including completed oneshots.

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
readiness. kinit passes a private writer on descriptor 12 and a control
reader on 13 using `KINIT_NOTIFY_FD` and `KINIT_CONFIG_FD`. A single
`KC_READY` cell on 12 completes one-shot readiness. A streaming daemon
sends `KC_STREAM` and keeps both pipes open. EOF before readiness, an
unknown handshake or a timeout fails the start. The protocol and cell
values are in [kcontrol.h](../kinit/include/kcontrol.h).

`kstatd` publishes its first snapshot by rename before announcing readiness.
Each later publication sends a heartbeat. The installed `WatchdogSec=5`
sets the deadline in positive integer guest seconds. A missed deadline
kills the process group and the normal restart policy applies. Use
`kctl service-watchdogs [yes|no]` for the global switch. Runtime
`WatchdogUSec=` accepts zero to disable, or at least 100000 in multiples
of 1000. A watchdog requires a notify stream.

`kctl service-log-level kstatd [LEVEL]` accepts syslog severity names
or 0 through 7. `kctl service-log-target kstatd [TARGET]` accepts
`journal`, `console`, `null` and `auto` (journal). Omitting the value
queries the live daemon. The daemon applies changes before acknowledging
them. Its snapshot reports have info severity. Heartbeats are independent
of logging. Other programs must implement the stream protocol to accept
these commands.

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
python3 tests/test_trinitas_services.py --workdir build/trinity/units \
    --disk --output build/validation/service-disk
python3 tests/test_trinitas_services.py --workdir build/trinity/units \
    --disk-full --output build/validation/service-full
python3 tests/test_trinitas_services.py --workdir build/trinity/units \
    --disk-upgrade --output build/validation/service-upgrade
```

Use a fresh output directory. The test records the image hash, symbol
addresses, guest UART and fetch trace. It checks the Linux handoff,
supervision, IPC, service execution, denial paths, restart and Linux halt.
The tests also exercise burst input, CRLF, editing, interrupt and EOF
delivery. The overrides run verifies a successful reload with an unchanged
main PID, rejected edits, restoration of the installed unit and cleanup.
Additional modes use the same invocation with `--management` for marked jobs,
live log controls and exit, `--activation` for timers and paths, `--watchdog`
for a frozen service, and `--reexec` or `--soft-reboot` for PID 1 replacement.
`--disk` uses one disposable disk across three separate K3VM processes.
It checks file contents, service activation and policy, an orderly halt,
a terminal interrupt and two native program launches after restart.
`--disk-full` starts with a populated v2 fixture and exercises both data
and catalog exhaustion, truncated program rejection and a failed settings
commit. `--disk-upgrade` migrates a fragmented v1 file, installs a T27X
program and verifies the resulting on-disk sector chain. Each VM keeps
the 4,000,000,000-step and 600-second limits.
