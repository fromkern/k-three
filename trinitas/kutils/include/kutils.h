/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KUTILS_H
#define TRINITAS_KUTILS_H
#define KU_WORD_MAX 3812798742493L
#define KU_CAT 0
#define KU_HEAD 1
#define KU_TAIL 2
#define KU_GREP 3
#define KU_WC 4
#define KU_IO_ERROR -1
#define KU_LIMIT -2
#define KU_INVALID -3
#define KU_LINE_CAP 729
#define KU_TAIL_CAP 4374
/* Read/write callbacks transfer native characters, not packed binary records.
 * read: 1 character, 0 EOF, negative failure. write: 0 success, negative failure. */
typedef int (*ku_read)(void *context, char *character);
typedef int (*ku_write)(void *context, char character);
struct ku_stream { ku_read read; ku_write write; void *context; };
struct ku_stats { long lines; long words; long characters; long matches; };
struct ku_workspace { char line[KU_LINE_CAP]; char tail[KU_TAIL_CAP]; };
int ku_parse_count(const char *text, long *value);
int ku_contains(const char *line, int length, const char *pattern);
int ku_text(struct ku_stream *stream, struct ku_workspace *workspace,
            int operation, long count, const char *pattern, struct ku_stats *stats);
#endif
