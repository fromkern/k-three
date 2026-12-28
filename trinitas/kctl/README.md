<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kctl

The [Linux services profile](../docs/linux-services.md) builds
`src/linux.c` into the supervised shell. The `kctl` command
sends native-cell requests to PID 1. Try `kctl status console`,
`kctl start uptime` and `kctl logs uptime`. See the linked command
inventory for limitations.

Use `kctl list-machines` to inspect the local guest and `kctl list-timers --all`
or `kctl list-paths --all` for registered triggers. With `kstatd` running,
`kctl service-log-level kstatd` queries the daemon and `journalctl -u kstatd`
reads its journal. `kctl daemon-reexec` keeps the current services and shell.
`kctl soft-reboot` ends the current session and restarts userspace.

The separate host frontend in `../kinit/kctl/main.c` validates requests
with the K1 codec in `../kinit/src/ipc.c`. It has no connection to the
guest and returns an unavailable-transport error.
