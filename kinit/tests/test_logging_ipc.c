/* SPDX-License-Identifier: EUPL-1.2 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "logging.h"
#include "ipc.h"
struct sink_state { int writes; int rotations; int fail_write; int fail_rotate; };
static int sink(void *context, int operation, const char *text, int length)
{
    struct sink_state *state = context;
    if (operation == KI_LOG_SINK_ROTATE) {
        state->rotations++;
        return state->fail_rotate ? -1 : 0;
    }
    assert(text[length - 1] == '\n');
    assert(text[length] == 0);
    state->writes++;
    return state->fail_write ? -1 : length;
}
static void logging_cases(void)
{
    struct ki_logger logger;
    struct sink_state state = {0, 0, 0, 0};
    char oversized[KI_LOG_MESSAGE + 1];
    int i;
    assert(ki_log_init(0, 0) == -1);
    assert(ki_log_init(&logger, 4) == -1);
    assert(ki_log_init(&logger, KI_LOG_INFO) == 0);
    assert(ki_log_write(&logger, 0, KI_LOG_DEBUG, "init", "filtered") == 1);
    assert(logger.count == 0);
    for (i = 0; i < KI_LOG_CAPACITY + 4; i++) {
        assert(ki_log_write(&logger, i, KI_LOG_INFO, "console", "ready") == 0);
    }
    assert(logger.count == KI_LOG_CAPACITY && logger.dropped == 4);
    assert(ki_log_get(&logger, 0)->time_ms == 4);
    assert(strcmp(ki_log_get(&logger, 26)->service, "console") == 0);
    assert(ki_log_get(&logger, -1) == 0 && ki_log_get(&logger, 27) == 0);
    assert(ki_log_write(&logger, 0, KI_LOG_INFO, "init", "backwards") == -1);
    assert(ki_log_write(&logger, 32, KI_LOG_INFO, "init", "injected\nrecord") == -1);
    memset(oversized, 'a', sizeof oversized);
    oversized[KI_LOG_MESSAGE] = 0;
    assert(ki_log_write(&logger, 32, KI_LOG_INFO, "init", oversized) == -1);
    assert(ki_log_write(&logger, 32, KI_LOG_INFO, "", "empty attribution") == -1);
    assert(ki_log_write(&logger, 32, KI_LOG_INFO, 0, "null") == -1);
    assert(ki_log_write(&logger, 32, 4, "init", "bad severity") == -1);
    assert(ki_log_attach(&logger, sink, &state, 25) == 0);
    assert(ki_log_write(&logger, 32, KI_LOG_WARN, "x", "one") == 0);
    assert(ki_log_write(&logger, 33, KI_LOG_WARN, "x", "two") == 0);
    assert(state.rotations == 0 && logger.sink_used == 24);
    state.fail_rotate = 1;
    assert(ki_log_write(&logger, 34, KI_LOG_WARN, "x", "three") == -2);
    assert(logger.sink_used == 24 && state.writes == 2);
    state.fail_rotate = 0;
    state.fail_write = 1;
    assert(ki_log_write(&logger, 35, KI_LOG_WARN, "x", "four") == -2);
    assert(logger.sink_used == 0 && state.rotations == 2);
    state.fail_write = 0;
    assert(ki_log_write(&logger, 36, KI_LOG_WARN, "x", "five") == 0);
    assert(logger.sink_used == 13);
    assert(ki_log_attach(&logger, sink, &state, 1) == 0);
    assert(ki_log_write(&logger, 37, KI_LOG_WARN, "x", "oversize sink record") == -2);
    assert(ki_log_attach(&logger, sink, &state, KI_LOG_WORD_MAX) == 0);
    assert(ki_log_write(&logger, KI_LOG_WORD_MAX, KI_LOG_ERROR, "init", "native bound") == 0);
    assert(ki_log_get(&logger, 26)->time_ms == KI_LOG_WORD_MAX);
    assert(ki_log_write(&logger, KI_LOG_WORD_MAX + 1, KI_LOG_ERROR, "init", "overflow") == -1);
    logger.dropped = KI_LOG_WORD_MAX;
    assert(ki_log_write(&logger, KI_LOG_WORD_MAX, KI_LOG_INFO, "init", "saturation") == 0);
    assert(logger.dropped == KI_LOG_WORD_MAX);
    puts("host logging: ring eviction, filtering, attribution, bounds, monotonic time, sink failure and rotation passed");
}
static void ipc_cases(void)
{
    struct ki_request request;
    char message[KI_IPC_CAPACITY];
    char altered[KI_IPC_CAPACITY];
    int command;
    int n;
    int length;
    for (command = 0; command < KI_CTL_COMMANDS; command++) {
        const char *service = ki_ipc_needs_service(command) ? "console.service" : "";
        length = ki_ipc_encode(command, service, message, KI_IPC_CAPACITY);
        assert(length > 0);
        assert(ki_ipc_decode(message, length, &request) == KI_IPC_OK);
        assert(request.command == command && strcmp(service, request.service) == 0);
        assert(ki_ipc_authorize(&request, 0) == KI_IPC_OK);
        assert(ki_ipc_authorize(&request, -1) == KI_IPC_PERMISSION);
        if (command == KI_CTL_STATUS || command == KI_CTL_LIST || command == KI_CTL_FAILED || command == KI_CTL_DEPENDENCIES)
            assert(ki_ipc_authorize(&request, 1000) == KI_IPC_OK);
        else assert(ki_ipc_authorize(&request, 1000) == KI_IPC_PERMISSION);
        for (n = 0; n < length; n++) assert(ki_ipc_decode(message, n, &request) == KI_IPC_INVALID);
        memcpy(altered, message, (size_t)length + 1);
        altered[6] = '2';
        assert(ki_ipc_decode(altered, length, &request) == KI_IPC_INVALID);
        altered[6] = '1';
        altered[length] = '\n';
        assert(ki_ipc_decode(altered, length + 1, &request) == KI_IPC_INVALID);
    }
    assert(ki_ipc_encode(KI_CTL_START, "../bad", message, KI_IPC_CAPACITY) == KI_IPC_INVALID);
    assert(ki_ipc_encode(KI_CTL_START, "x;halt", message, KI_IPC_CAPACITY) == KI_IPC_INVALID);
    assert(ki_ipc_encode(KI_CTL_START, "", message, KI_IPC_CAPACITY) == KI_IPC_INVALID);
    assert(ki_ipc_encode(KI_CTL_LIST, "unexpected", message, KI_IPC_CAPACITY) == KI_IPC_INVALID);
    assert(ki_ipc_encode(KI_CTL_LIST, "", message, 4) == KI_IPC_INVALID);
    assert(ki_ipc_encode(99, "", message, KI_IPC_CAPACITY) == KI_IPC_INVALID);
    assert(ki_ipc_decode(0, 20, &request) == KI_IPC_INVALID);
    assert(ki_ipc_decode(message, KI_IPC_CAPACITY, &request) == KI_IPC_INVALID);
    length = ki_ipc_encode(KI_CTL_START, "console", message, KI_IPC_CAPACITY);
    message[15] = 0;
    assert(ki_ipc_decode(message, length, &request) == KI_IPC_INVALID);
    memset(message, 'a', sizeof message);
    assert(ki_ipc_command(message) == KI_IPC_INVALID);
    request.command = KI_CTL_START;
    memset(request.service, 'a', sizeof request.service);
    assert(ki_ipc_authorize(&request, 0) == KI_IPC_INVALID);
    puts("host IPC: all commands, exact framing, truncation, version, injection, bounds and authorization passed");
}
int main(void)
{
    logging_cases();
    ipc_cases();
    return 0;
}
