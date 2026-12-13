/* SPDX-License-Identifier: EUPL-1.2 */
#include "logging.h"
static int text_length(const char *text, int capacity)
{
    int i;
    if (!text) return -1;
    for (i = 0; i < capacity; i++) {
        if (text[i] == 0) return i;
        if (text[i] < 32 || text[i] > 126) return -1;
    }
    return -1;
}
static int append_number(char *text, int at, long value)
{
    char reverse[27];
    int count = 0;
    do {
        reverse[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value > 0);
    while (count > 0) text[at++] = reverse[--count];
    return at;
}
int ki_log_init(struct ki_logger *log, int threshold)
{
    if (!log || threshold < KI_LOG_DEBUG || threshold > KI_LOG_ERROR) return -1;
    log->head = 0;
    log->count = 0;
    log->threshold = threshold;
    log->dropped = 0;
    log->last_time = -1;
    log->sink_used = 0;
    log->sink_limit = 0;
    log->sink = 0;
    log->sink_context = 0;
    return 0;
}
int ki_log_attach(struct ki_logger *log, ki_log_sink sink, void *context, long limit)
{
    if (!log || !sink || limit < 1 || limit > KI_LOG_WORD_MAX) return -1;
    log->sink = sink;
    log->sink_context = context;
    log->sink_used = 0;
    log->sink_limit = limit;
    return 0;
}
int ki_log_write(struct ki_logger *log, long time_ms, int severity,
                 const char *service, const char *message)
{
    int service_len = text_length(service, KI_LOG_SERVICE);
    int message_len = text_length(message, KI_LOG_MESSAGE);
    int i;
    int at = 0;
    int index;
    char line[243];
    struct ki_log_record *record;
    if (!log || service_len < 1 || message_len < 0 || time_ms < 0 ||
        time_ms > KI_LOG_WORD_MAX || time_ms < log->last_time ||
        severity < KI_LOG_DEBUG || severity > KI_LOG_ERROR) return -1;
    log->last_time = time_ms;
    if (severity < log->threshold) return 1;
    index = (log->head + log->count) % KI_LOG_CAPACITY;
    if (log->count == KI_LOG_CAPACITY) {
        log->head = (log->head + 1) % KI_LOG_CAPACITY;
        if (log->dropped < KI_LOG_WORD_MAX) log->dropped++;
    } else log->count++;
    record = &log->records[index];
    record->time_ms = time_ms;
    record->severity = severity;
    for (i = 0; i <= service_len; i++) record->service[i] = service[i];
    for (i = 0; i <= message_len; i++) record->message[i] = message[i];
    if (!log->sink) return 0;
    at = append_number(line, at, time_ms);
    line[at++] = ' ';
    line[at++] = (char)('0' + severity);
    line[at++] = ' ';
    for (i = 0; i < service_len; i++) line[at++] = service[i];
    line[at++] = ':';
    line[at++] = ' ';
    for (i = 0; i < message_len; i++) line[at++] = message[i];
    line[at++] = '\n';
    line[at] = 0;
    if (at > log->sink_limit) return -2;
    if (log->sink_used > log->sink_limit - at) {
        if (log->sink(log->sink_context, KI_LOG_SINK_ROTATE, "", 0) != 0) return -2;
        log->sink_used = 0;
    }
    if (log->sink(log->sink_context, KI_LOG_SINK_WRITE, line, at) != at) return -2;
    log->sink_used += at;
    return 0;
}
const struct ki_log_record *ki_log_get(const struct ki_logger *log, int ordinal)
{
    if (!log || ordinal < 0 || ordinal >= log->count) return 0;
    return &log->records[(log->head + ordinal) % KI_LOG_CAPACITY];
}
