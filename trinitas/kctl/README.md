<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kctl

The command source and versioned IPC codec remain in ../kinit/kctl/main.c and
../kinit/src/ipc.c to preserve the service manager's shared interface and history.
The unified build places the host frontend at build/host/kctl. Commands validate
requests and explicitly return transport unavailable. An authenticated native
transport and response/dispatch protocol must precede real service operations.
