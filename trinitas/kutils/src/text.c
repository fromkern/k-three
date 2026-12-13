/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils.h"
int ku_parse_count(const char *text, long *value)
{
    long n = 0;
    int i = 0;
    if (!text || !value || !text[0]) return KU_INVALID;
    while (text[i]) {
        int digit = text[i++] - '0';
        if (digit < 0 || digit > 9 || n > (KU_WORD_MAX - digit) / 10) return KU_INVALID;
        n = n * 10 + digit;
    }
    *value = n;
    return 0;
}
int ku_contains(const char *line, int length, const char *pattern)
{
    int p = 0, i, j;
    if (!line || !pattern || length < 0) return KU_INVALID;
    while (pattern[p]) {
        if (p >= KU_LINE_CAP - 1) return KU_LIMIT;
        p++;
    }
    for (i = 0; i <= length - p; i++) {
        j = 0;
        while (j < p && line[i + j] == pattern[j]) j++;
        if (j == p) return 1;
    }
    return 0;
}
static int emit(struct ku_stream *stream, const char *text, int length)
{
    int i;
    for (i = 0; i < length; i++) if (stream->write(stream->context, text[i]) < 0) return KU_IO_ERROR;
    return 0;
}
static int grep_line(struct ku_stream *stream, struct ku_workspace *w,
                     const char *pattern, int length, struct ku_stats *stats)
{
    int found = ku_contains(w->line, length, pattern);
    if (found < 0) return found;
    if (found) {
        if (stats->matches == KU_WORD_MAX) return KU_LIMIT;
        stats->matches++;
        return emit(stream, w->line, length);
    }
    return 0;
}
int ku_text(struct ku_stream *stream, struct ku_workspace *w,
            int operation, long count, const char *pattern, struct ku_stats *stats)
{
    char c;
    int result, in_word = 0, line_size = 0, used = 0, head = 0, wrapped = 0;
    long tail_lines = 0;
    if (!stream || !stream->read || !stream->write || !w || !stats ||
        operation < KU_CAT || operation > KU_WC || count < 0 || count > KU_WORD_MAX ||
        (operation == KU_GREP && !pattern)) return KU_INVALID;
    stats->lines = 0; stats->words = 0; stats->characters = 0; stats->matches = 0;
    if ((operation == KU_HEAD || operation == KU_TAIL) && count == 0) return 0;
    while ((result = stream->read(stream->context, &c)) > 0) {
        int whitespace = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
        if (stats->characters == KU_WORD_MAX || (c == '\n' && stats->lines == KU_WORD_MAX) ||
            (!whitespace && !in_word && stats->words == KU_WORD_MAX)) return KU_LIMIT;
        stats->characters++;
        if (c == '\n') stats->lines++;
        if (!whitespace && !in_word) stats->words++;
        in_word = !whitespace;
        if (operation == KU_CAT || operation == KU_HEAD) {
            if (stream->write(stream->context, c) < 0) return KU_IO_ERROR;
            if (operation == KU_HEAD && c == '\n' && stats->lines >= count) return 0;
        } else if (operation == KU_GREP) {
            if (line_size >= KU_LINE_CAP) return KU_LIMIT;
            w->line[line_size++] = c;
            if (c == '\n') {
                result = grep_line(stream, w, pattern, line_size, stats);
                if (result < 0) return result;
                line_size = 0;
            }
        } else if (operation == KU_TAIL) {
            if (used == KU_TAIL_CAP) {
                if (w->tail[head] == '\n') tail_lines--;
                head = (head + 1) % KU_TAIL_CAP;
                wrapped = 1;
            } else used++;
            w->tail[(head + used - 1) % KU_TAIL_CAP] = c;
            if (c == '\n') tail_lines++;
        }
    }
    if (result < 0) return KU_IO_ERROR;
    if (operation == KU_GREP && line_size) return grep_line(stream, w, pattern, line_size, stats);
    if (operation == KU_TAIL && used) {
        int start = used, n;
        long lines = 0;
        if (w->tail[(head + used - 1) % KU_TAIL_CAP] != '\n') lines = 1;
        while (start > 0) {
            start--;
            if (w->tail[(head + start) % KU_TAIL_CAP] == '\n') {
                lines++;
                if (lines > count) { start++; break; }
            }
        }
        /* A wrapped leading fragment cannot be reported as a complete line. */
        if (wrapped && start == 0 && tail_lines <= count) return KU_LIMIT;
        for (n = start; n < used; n++)
            if (stream->write(stream->context, w->tail[(head + n) % KU_TAIL_CAP]) < 0) return KU_IO_ERROR;
    }
    return 0;
}
