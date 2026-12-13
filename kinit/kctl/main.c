/* SPDX-License-Identifier: EUPL-1.2 */
/* Host command-line validation frontend. No native IPC transport exists yet. */
#include <stdio.h>
#include <string.h>
#include "ipc.h"
int main(int argc, char **argv)
{
    char message[KI_IPC_CAPACITY];
    int command;
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        puts("kctl status|list|reload|failed|reboot|poweroff|rescue\n"
             "kctl start|stop|restart|enable|disable|dependencies|logs SERVICE\n"
             "Transport unavailable: command validation only in this build.");
        return 0;
    }
    if (argc < 2 || argc > 3 || (command = ki_ipc_command(argv[1])) < 0 ||
        ki_ipc_encode(command, argc == 3 ? argv[2] : "", message, sizeof message) < 0) {
        fputs("kctl: invalid command or service; see --help\n", stderr);
        return 2;
    }
    fputs("kctl: native authenticated local IPC transport unavailable\n", stderr);
    return 3;
}
