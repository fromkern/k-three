/* SPDX-License-Identifier: EUPL-1.2 */
#include "trklibc.h"
static long memory[81];
static struct tr_arena arena;
static char buffer[27];
static char characters[2];
static struct tr_io io;
int main(void)
{
    long number;
    long *a;
    long *b;
    if (tr_parse_long("-3812798742493", &number) || number != TR_WORD_MIN) return -1;
    if (tr_format_long(number, buffer, 27) != 14 || tr_strcmp(buffer, "-3812798742493")) return -2;
    if (tr_parse_long("3812798742494", &number) != -TR_ERANGE) return -3;
    if (tr_strcpy_checked(buffer, 27, "abcdefg")) return -4;
    tr_memmove(buffer + 1, buffer, 8);
    if (tr_strcmp(buffer, "aabcdefg")) return -5;
    if (tr_arena_init(&arena, memory, 81)) return -6;
    a = tr_calloc(&arena, 3, 3);
    if (!a || a[8]) return -7;
    a[0] = TR_WORD_MIN;
    b = tr_realloc(&arena, a, 27);
    if (!b || b[0] != TR_WORD_MIN) return -8;
    if (tr_free(&arena, b) || tr_arena_available(&arena) != 81 || arena.count != 1) return -9;
    if (tr_native_io(&io) != -TR_ENOSYS) return -10;
    characters[0] = 9841;
    characters[1] = -9841;
    if (characters[0] != 9841 || characters[1] != -9841) return -11;
    return 42;
}
