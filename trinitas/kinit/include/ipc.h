/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_IPC_H
#define KINIT_IPC_H
#define KI_IPC_VERSION 1
#define KI_IPC_CAPACITY 128
#define KI_IPC_SERVICE 48
#define KI_IPC_OK 0
#define KI_IPC_INVALID -1
#define KI_IPC_PERMISSION -2
#define KI_IPC_UNAVAILABLE -3
#define KI_CTL_STATUS 0
#define KI_CTL_LIST 1
#define KI_CTL_START 2
#define KI_CTL_STOP 3
#define KI_CTL_RESTART 4
#define KI_CTL_ENABLE 5
#define KI_CTL_DISABLE 6
#define KI_CTL_RELOAD 7
#define KI_CTL_FAILED 8
#define KI_CTL_DEPENDENCIES 9
#define KI_CTL_LOGS 10
#define KI_CTL_REBOOT 11
#define KI_CTL_POWEROFF 12
#define KI_CTL_RESCUE 13
#define KI_CTL_COMMANDS 14
struct ki_request { int command; char service[KI_IPC_SERVICE]; };
int ki_ipc_command(const char *name);
const char *ki_ipc_command_name(int command);
int ki_ipc_needs_service(int command);
/* Encode returns character count, excludes NUL. Decode exact framing. */
int ki_ipc_encode(int command, const char *service, char *out, int capacity);
int ki_ipc_decode(const char *message, int length, struct ki_request *request);
/* Peer uid comes from an authenticated kernel transport, NEVER the message. */
int ki_ipc_authorize(const struct ki_request *request, long peer_uid);
#endif
