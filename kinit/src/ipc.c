/* SPDX-License-Identifier: EUPL-1.2 */
#include "ipc.h"
static int equal(const char *a, const char *b)
{
    int i = 0;
    if (!a || !b) return 0;
    while (i < KI_IPC_CAPACITY && a[i] && a[i] == b[i]) i++;
    return i < KI_IPC_CAPACITY && a[i] == b[i];
}
const char *ki_ipc_command_name(int command)
{
    switch (command) {
    case KI_CTL_STATUS: return "status";
    case KI_CTL_LIST: return "list";
    case KI_CTL_START: return "start";
    case KI_CTL_STOP: return "stop";
    case KI_CTL_RESTART: return "restart";
    case KI_CTL_ENABLE: return "enable";
    case KI_CTL_DISABLE: return "disable";
    case KI_CTL_RELOAD: return "reload";
    case KI_CTL_FAILED: return "failed";
    case KI_CTL_DEPENDENCIES: return "dependencies";
    case KI_CTL_LOGS: return "logs";
    case KI_CTL_REBOOT: return "reboot";
    case KI_CTL_POWEROFF: return "poweroff";
    case KI_CTL_RESCUE: return "rescue";
    default: return 0;
    }
}
int ki_ipc_command(const char *name)
{
    int i;
    for (i = 0; i < KI_CTL_COMMANDS; i++) {
        if (equal(name, ki_ipc_command_name(i))) return i;
    }
    return KI_IPC_INVALID;
}
int ki_ipc_needs_service(int command)
{
    return command == KI_CTL_START || command == KI_CTL_STOP ||
        command == KI_CTL_RESTART || command == KI_CTL_ENABLE ||
        command == KI_CTL_DISABLE || command == KI_CTL_DEPENDENCIES ||
        command == KI_CTL_LOGS;
}
static int service_length(const char *service)
{
    int i;
    if (!service) return -1;
    for (i = 0; i < KI_IPC_SERVICE; i++) {
        char c = service[i];
        if (c == 0) return i;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return -1;
        if (i == 0 && (c == '.' || c == '-')) return -1;
    }
    return -1;
}
int ki_ipc_encode(int command, const char *service, char *out, int capacity)
{
    const char *name = ki_ipc_command_name(command);
    const char *header = "KINIT 1\n";
    int service_len = service_length(service);
    int i;
    int at = 0;
    int name_len = 0;
    if (!name || !out || capacity < 1 || service_len < 0) return KI_IPC_INVALID;
    if ((ki_ipc_needs_service(command) && service_len == 0) ||
        (!ki_ipc_needs_service(command) && service_len != 0)) return KI_IPC_INVALID;
    while (name[name_len]) name_len++;
    if (capacity < 8 + name_len + service_len + 3) return KI_IPC_INVALID;
    for (i = 0; i < 8; i++) out[at++] = header[i];
    for (i = 0; i < name_len; i++) out[at++] = name[i];
    out[at++] = '\n';
    for (i = 0; i < service_len; i++) out[at++] = service[i];
    out[at++] = '\n';
    out[at] = 0;
    return at;
}
int ki_ipc_decode(const char *message, int length, struct ki_request *request)
{
    const char *header = "KINIT 1\n";
    char command[20];
    char service[KI_IPC_SERVICE];
    int i;
    int at = 8;
    int n = 0;
    int code;
    if (!message || !request || length < 11 || length >= KI_IPC_CAPACITY) return KI_IPC_INVALID;
    for (i = 0; i < 8; i++) if (message[i] != header[i]) return KI_IPC_INVALID;
    while (at < length && message[at] != '\n') {
        if (n >= 19 || message[at] < 'a' || message[at] > 'z') return KI_IPC_INVALID;
        command[n++] = message[at++];
    }
    if (at >= length) return KI_IPC_INVALID;
    command[n] = 0;
    code = ki_ipc_command(command);
    if (code < 0) return KI_IPC_INVALID;
    at++;
    n = 0;
    while (at < length && message[at] != '\n') {
        if (n >= KI_IPC_SERVICE - 1) return KI_IPC_INVALID;
        service[n++] = message[at++];
    }
    if (at != length - 1 || message[at] != '\n') return KI_IPC_INVALID;
    service[n] = 0;
    if (service_length(service) != n) return KI_IPC_INVALID;
    if ((ki_ipc_needs_service(code) && n == 0) ||
        (!ki_ipc_needs_service(code) && n != 0)) return KI_IPC_INVALID;
    request->command = code;
    for (i = 0; i <= n; i++) request->service[i] = service[i];
    return KI_IPC_OK;
}
int ki_ipc_authorize(const struct ki_request *request, long peer_uid)
{
    int command;
    int n;
    if (!request || peer_uid < 0 || peer_uid > 3812798742493L) return KI_IPC_PERMISSION;
    command = request->command;
    n = service_length(request->service);
    if (command < 0 || command >= KI_CTL_COMMANDS || n < 0 ||
        (ki_ipc_needs_service(command) && n == 0) ||
        (!ki_ipc_needs_service(command) && n != 0)) return KI_IPC_INVALID;
    if (command == KI_CTL_STATUS || command == KI_CTL_LIST || command == KI_CTL_FAILED ||
        command == KI_CTL_DEPENDENCIES) return KI_IPC_OK;
    return peer_uid == 0 ? KI_IPC_OK : KI_IPC_PERMISSION;
}
