<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kctl

The [Linux services profile](../docs/linux-services.md) builds
`src/linux.c` into the supervised shell. The kctl and systemctl commands
send native-cell requests to PID 1. Try `kctl status console`,
`kctl start uptime` and `kctl logs uptime`. See the linked command
inventory for limitations.

The separate host frontend in `../kinit/kctl/main.c` validates requests
with the K1 codec in `../kinit/src/ipc.c`. It has no connection to the
guest and returns an unavailable-transport error.
