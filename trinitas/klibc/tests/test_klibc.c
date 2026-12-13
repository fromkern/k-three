/* SPDX-License-Identifier: EUPL-1.2 */
#include "trklibc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static long arena_memory[256];
static struct tr_arena arena;
static char output[128];
static long written;
static long writer(void *context, long fd, const char *text, long count)
{
    long n = count > 2 ? 2 : count;
    (void)context;
    assert(fd == 1);
    tr_memcpy(output + written, text, n);
    written += n;
    return n;
}
static long empty_writer(void *context, long fd, const char *text, long count)
{
    (void)context; (void)fd; (void)text; (void)count;
    return 0;
}
static long bad_reader(void *context, long fd, char *text, long count)
{
    (void)context; (void)fd; (void)text;
    return count + 1;
}
int main(void)
{
    char buffer[80];
    char before[80];
    long number = 15;
    long *a;
    long *b;
    long *blocks[TR_ARENA_BLOCKS];
    struct tr_io io;
    char *argv[] = {"program", "arg", 0};
    char *envp[] = {"HOME=/", "PATH=/bin", "EMPTY=", 0};
    struct tr_startup startup = {2, argv, envp};
    int i;
    assert(tr_strlen("") == 0 && tr_strlen("abc") == 3);
    assert(tr_strlen(0) == -TR_EINVAL);
    assert(tr_strnlen("abc", 2) == 2 && tr_strnlen("abc", 4) == 3);
    assert(tr_strcmp("a", "b") < 0 && tr_strcmp("ab", "a") > 0);
    assert(tr_strncmp("abc", "abd", 2) == 0);
    assert(!tr_strcpy_checked(buffer, sizeof(buffer), "hello"));
    assert(!strcmp(buffer, "hello"));
    strcpy(before, buffer);
    assert(tr_strcpy_checked(buffer, 3, "hello") == -TR_ERANGE && !strcmp(before, buffer));
    assert(tr_memcpy(0, "abc", 1) == 0);
    assert(tr_memcpy(buffer, "abcdefgh", 9) == buffer);
    tr_memmove(buffer + 1, buffer, 7);
    assert(!memcmp(buffer, "aabcdefg", 8));
    tr_memmove(buffer, buffer + 1, 7);
    assert(!memcmp(buffer, "abcdefg", 7));
    tr_memset(buffer, 'z', 7);
    assert(tr_memcmp(buffer, "zzzzzzz", 7) == 0);
    assert(tr_memcmp("a", "b", 1) < 0);
    assert(!tr_parse_long("3812798742493", &number) && number == TR_WORD_MAX);
    assert(!tr_parse_long("-3812798742493", &number) && number == TR_WORD_MIN);
    assert(tr_format_long(number, buffer, sizeof(buffer)) == 14 && !strcmp(buffer, "-3812798742493"));
    assert(tr_format_long(0, buffer, sizeof(buffer)) == 1 && !strcmp(buffer, "0"));
    assert(tr_format_long(TR_WORD_MAX, buffer, 13) == -TR_ERANGE);
    assert(tr_parse_long("3812798742494", &number) == -TR_ERANGE);
    assert(tr_parse_long("-3812798742494", &number) == -TR_ERANGE);
    assert(tr_parse_long("99999999999999999999999", &number) == -TR_ERANGE);
    assert(tr_parse_long("1x", &number) == -TR_EINVAL);
    assert(tr_parse_long("-", &number) == -TR_EINVAL);
    assert(tr_parse_long(" 1", &number) == -TR_EINVAL);
    assert(!tr_arena_init(&arena, arena_memory, 256));
    a = tr_alloc(&arena, 10);
    b = tr_alloc(&arena, 20);
    assert(a == arena_memory && b == arena_memory + 10);
    assert(tr_arena_available(&arena) == 226);
    assert(tr_free(&arena, a + 1) == -TR_EINVAL);
    assert(!tr_free(&arena, a));
    assert(tr_free(&arena, a) == -TR_EINVAL);
    assert(!tr_free(&arena, b));
    assert(arena.count == 1 && tr_arena_available(&arena) == 256);
    assert(!tr_alloc(&arena, 0) && !tr_alloc(&arena, TR_WORD_MAX));
    for (i = 0; i < TR_ARENA_BLOCKS - 1; i++) assert((blocks[i] = tr_alloc(&arena, 1)) != 0);
    assert(!tr_alloc(&arena, 1)); /* metadata exhausted despite free storage */
    blocks[63] = tr_alloc(&arena, 193);
    assert(blocks[63] && tr_arena_available(&arena) == 0);
    for (i = 0; i < TR_ARENA_BLOCKS; i++) assert(!tr_free(&arena, blocks[i]));
    assert(arena.count == 1 && tr_arena_available(&arena) == 256);
    a = tr_calloc(&arena, 3, 2);
    assert(a && a[0] == 0 && a[5] == 0);
    a[0] = TR_WORD_MIN; a[5] = TR_WORD_MAX;
    b = tr_realloc(&arena, a, 10);
    assert(b && b[0] == TR_WORD_MIN && b[5] == TR_WORD_MAX);
    assert(!tr_realloc(&arena, b, 1000) && b[0] == TR_WORD_MIN);
    assert(!tr_calloc(&arena, TR_WORD_MAX, 2));
    assert(!tr_free(&arena, b));
    io.context = 0; io.read = bad_reader; io.write = writer;
    assert(tr_write_all(&io, 1, "abcdefg", 7) == 7 && !memcmp(output, "abcdefg", 7));
    assert(tr_read(&io, 0, buffer, 2) == -TR_EIO);
    io.write = empty_writer;
    assert(tr_write_all(&io, 1, "a", 1) == -TR_EIO);
    assert(tr_native_io(&io) == -TR_ENOSYS);
    assert(tr_read(&io, 0, buffer, 2) == -TR_ENOSYS);
    assert(tr_write(&io, -1, buffer, 1) == -TR_EINVAL);
    assert(!tr_startup_validate(&startup, 4, 3));
    assert(tr_startup_validate(&startup, 1, 3) == -TR_EINVAL);
    assert(tr_startup_validate(&startup, 4, 2) == -TR_ERANGE);
    assert(!strcmp(tr_getenv(&startup, "HOME"), "/"));
    assert(!strcmp(tr_getenv(&startup, "EMPTY"), ""));
    assert(tr_getenv(&startup, "HOM") == 0 && tr_getenv(&startup, "BAD=") == 0);
    puts("klibc host: memory/string, T27 parsing/formatting, arena/coalescing/exhaustion, I/O, startup/environment passed");
    return 0;
}
