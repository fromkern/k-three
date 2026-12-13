/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils.h"
static struct ku_workspace workspace;
static struct ku_stats stats;
static char output[81];
static int position;
static int written;
static int native_read(void *context, char *c)
{
    const char *text = context;
    if (!text[position]) return 0;
    *c = text[position++]; return 1;
}
static int native_write(void *context, char c)
{
    if (!context || written >= 80) return -1;
    output[written++] = c; output[written] = 0; return 0;
}
int main(void)
{
    struct ku_stream stream;
    long count;
    stream.read = native_read; stream.write = native_write; stream.context = "a b\nc\n";
    if (ku_parse_count("3812798742493", &count) || count != KU_WORD_MAX) return -1;
    if (!ku_parse_count("3812798742494", &count)) return -2;
    if (ku_text(&stream, &workspace, KU_HEAD, 1, "", &stats)) return -3;
    if (written != 4 || output[3] != '\n' || stats.words != 2) return -4;
    position = 0; written = 0;
    if (ku_text(&stream, &workspace, KU_TAIL, 1, "", &stats)) return -5;
    if (written != 2 || output[0] != 'c') return -6;
    position = 0; written = 0;
    if (ku_text(&stream, &workspace, KU_GREP, 0, "b", &stats)) return -7;
    if (stats.matches != 1 || written != 4) return -8;
    return 42;
}
