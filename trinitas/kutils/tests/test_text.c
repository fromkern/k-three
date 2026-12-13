/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct ku_workspace workspace;
struct test_stream { const char *input; int position; char output[16384]; int length; int fail_read; int fail_write; };
static int read_test(void *context, char *c)
{
    struct test_stream *s = context;
    if (s->fail_read) return -1;
    if (!s->input[s->position]) return 0;
    *c = s->input[s->position++];
    return 1;
}
static int write_test(void *context, char c)
{
    struct test_stream *s = context;
    if (s->fail_write || s->length >= (int)sizeof(s->output) - 1) return -1;
    s->output[s->length++] = c; s->output[s->length] = 0;
    return 0;
}
static int run(const char *input, int operation, long count, const char *pattern,
               const char *expected, struct ku_stats *stats)
{
    struct test_stream test = {0};
    struct ku_stream stream;
    int result;
    test.input = input;
    stream.read = read_test; stream.write = write_test; stream.context = &test;
    result = ku_text(&stream, &workspace, operation, count, pattern, stats);
    if (expected) assert(!strcmp(test.output, expected));
    return result;
}
int main(void)
{
    struct ku_stats stats;
    long n;
    static char large[KU_TAIL_CAP + 10];
    struct test_stream test = {0};
    struct ku_stream stream = { read_test, write_test, &test };
    assert(!ku_parse_count("3812798742493", &n) && n == KU_WORD_MAX);
    assert(ku_parse_count("3812798742494", &n) == KU_INVALID);
    assert(ku_parse_count("-1", &n) == KU_INVALID);
    assert(ku_parse_count("", &n) == KU_INVALID);
    assert(ku_parse_count("+1", &n) == KU_INVALID);
    assert(ku_parse_count("999999999999999999999999", &n) == KU_INVALID);
    assert(ku_parse_count("1x", &n) == KU_INVALID);
    assert(ku_contains("abc", 3, "") == 1);
    assert(ku_contains("abc", 3, "bc") == 1);
    assert(ku_contains("abc", 3, "cd") == 0);
    assert(!run("one two\nthree\tend", KU_CAT, 0, "", "one two\nthree\tend", &stats));
    assert(stats.lines == 1 && stats.words == 4 && stats.characters == 17);
    assert(!run("a\nb\nc\n", KU_HEAD, 2, "", "a\nb\n", &stats));
    assert(!run("a\nb\nc\n", KU_HEAD, 0, "", "", &stats));
    assert(!run("a\nb\nc\n", KU_TAIL, 2, "", "b\nc\n", &stats));
    assert(!run("a\nb\nc", KU_TAIL, 2, "", "b\nc", &stats));
    assert(!run("a\nb\nc", KU_TAIL, 9, "", "a\nb\nc", &stats));
    assert(!run("", KU_TAIL, 2, "", "", &stats));
    assert(!run("a\nb\nc", KU_TAIL, 0, "", "", &stats));
    assert(!run("hello\nworld\nshell", KU_GREP, 0, "hell", "hello\nshell", &stats));
    assert(stats.matches == 2);
    assert(!run("a b\nc", KU_WC, 0, "", "", &stats));
    assert(stats.lines == 1 && stats.words == 3 && stats.characters == 5);
    memset(large, 'a', sizeof(large) - 1);
    assert(run(large, KU_GREP, 0, "a", NULL, &stats) == KU_LIMIT);
    assert(run(large, KU_TAIL, 1, "", NULL, &stats) == KU_LIMIT);
    large[sizeof(large) - 3] = '\n'; large[sizeof(large) - 2] = 'z';
    assert(!run(large, KU_TAIL, 1, "", "z", &stats));
    test.input = "x"; test.fail_read = 1;
    assert(ku_text(&stream, &workspace, KU_CAT, 0, "", &stats) == KU_IO_ERROR);
    test.fail_read = 0; test.fail_write = 1;
    assert(ku_text(&stream, &workspace, KU_CAT, 0, "", &stats) == KU_IO_ERROR);
    puts("host kutils text: counts, stream filters, bounded tail/grep and errors passed");
    return 0;
}
