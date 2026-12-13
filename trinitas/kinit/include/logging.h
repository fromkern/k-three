/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_LOGGING_H
#define KINIT_LOGGING_H
#define KI_LOG_CAPACITY 27
#define KI_LOG_MESSAGE 162
#define KI_LOG_SERVICE 48
#define KI_LOG_WORD_MAX 3812798742493L
#define KI_LOG_DEBUG 0
#define KI_LOG_INFO 1
#define KI_LOG_WARN 2
#define KI_LOG_ERROR 3
#define KI_LOG_SINK_WRITE 0
#define KI_LOG_SINK_ROTATE 1
/* Sink writes are atomic records. Return length on write, zero on rotation,
 * negative on failure. Rotation is requested before the next record. */
typedef int (*ki_log_sink)(void *context, int operation, const char *text, int length);
struct ki_log_record {
    long time_ms;
    int severity;
    char service[KI_LOG_SERVICE];
    char message[KI_LOG_MESSAGE];
};
struct ki_logger {
    struct ki_log_record records[KI_LOG_CAPACITY];
    int head;
    int count;
    int threshold;
    long dropped;
    long last_time;
    long sink_used;
    long sink_limit;
    ki_log_sink sink;
    void *sink_context;
};
int ki_log_init(struct ki_logger *log, int threshold);
int ki_log_attach(struct ki_logger *log, ki_log_sink sink, void *context, long limit);
/* 0 stored, 1 filtered, -1 invalid, -2 sink failure (record still stored). */
int ki_log_write(struct ki_logger *log, long time_ms, int severity,
                 const char *service, const char *message);
/* Oldest record has ordinal zero; pointer valid until subsequent write. */
const struct ki_log_record *ki_log_get(const struct ki_logger *log, int ordinal);
#endif
