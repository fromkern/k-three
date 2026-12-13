/* SPDX-License-Identifier: EUPL-1.2 */
#include "logging.h"
#include "ipc.h"
static struct ki_logger logger;
static struct ki_request request;
static char message[KI_IPC_CAPACITY];
int main(void)
{
    int i;
    int length;
    if (ki_log_init(&logger, KI_LOG_INFO) != 0) return 1;
    for (i = 0; i < 30; i++) {
        if (ki_log_write(&logger, i, KI_LOG_INFO, "console", "ready") != 0) return 2;
    }
    if (logger.count != KI_LOG_CAPACITY || logger.dropped != 3) return 3;
    if (ki_log_get(&logger, 0)->time_ms != 3) return 4;
    if (ki_log_write(&logger, KI_LOG_WORD_MAX, KI_LOG_ERROR, "init", "bound") != 0) return 5;
    if (ki_log_get(&logger, 26)->time_ms != KI_LOG_WORD_MAX) return 6;
    if (ki_log_write(&logger, 0, KI_LOG_INFO, "init", "backwards") != -1) return 7;
    length = ki_ipc_encode(KI_CTL_START, "console", message, KI_IPC_CAPACITY);
    if (length <= 0 || ki_ipc_decode(message, length, &request) != 0) return 8;
    if (request.command != KI_CTL_START) return 9;
    if (ki_ipc_authorize(&request, 1000) != KI_IPC_PERMISSION) return 10;
    if (ki_ipc_authorize(&request, 0) != 0) return 11;
    message[6] = '2';
    if (ki_ipc_decode(message, length, &request) != KI_IPC_INVALID) return 12;
    return 42;
}
