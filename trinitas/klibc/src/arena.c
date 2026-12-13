/* SPDX-License-Identifier: EUPL-1.2 */
#include "trklibc.h"
int tr_arena_init(struct tr_arena *a, long *storage, long capacity)
{
    if (!a || !storage || capacity <= 0 || capacity > TR_WORD_MAX) return -TR_EINVAL;
    a->storage = storage;
    a->capacity = capacity;
    a->count = 1;
    a->blocks[0].offset = 0;
    a->blocks[0].length = capacity;
    a->blocks[0].used = 0;
    return 0;
}
long *tr_alloc(struct tr_arena *a, long count)
{
    int i;
    int j;
    if (!a || count <= 0 || count > TR_WORD_MAX) return 0;
    for (i = 0; i < a->count; i++) {
        if (a->blocks[i].used || a->blocks[i].length < count) continue;
        if (a->blocks[i].length > count) {
            if (a->count == TR_ARENA_BLOCKS) continue;
            for (j = a->count; j > i + 1; j--) {
                a->blocks[j].offset = a->blocks[j - 1].offset;
                a->blocks[j].length = a->blocks[j - 1].length;
                a->blocks[j].used = a->blocks[j - 1].used;
            }
            a->blocks[i + 1].offset = a->blocks[i].offset + count;
            a->blocks[i + 1].length = a->blocks[i].length - count;
            a->blocks[i + 1].used = 0;
            a->blocks[i].length = count;
            a->count++;
        }
        a->blocks[i].used = 1;
        return a->storage + a->blocks[i].offset;
    }
    return 0;
}
static void remove_block(struct tr_arena *a, int index)
{
    int i;
    for (i = index; i + 1 < a->count; i++) {
        a->blocks[i].offset = a->blocks[i + 1].offset;
        a->blocks[i].length = a->blocks[i + 1].length;
        a->blocks[i].used = a->blocks[i + 1].used;
    }
    a->count--;
}
int tr_free(struct tr_arena *a, long *allocation)
{
    int i;
    if (!a || !allocation) return -TR_EINVAL;
    for (i = 0; i < a->count; i++) {
        if (a->storage + a->blocks[i].offset != allocation) continue;
        if (!a->blocks[i].used) return -TR_EINVAL;
        a->blocks[i].used = 0;
        if (i + 1 < a->count && !a->blocks[i + 1].used) {
            a->blocks[i].length += a->blocks[i + 1].length;
            remove_block(a, i + 1);
        }
        if (i > 0 && !a->blocks[i - 1].used) {
            a->blocks[i - 1].length += a->blocks[i].length;
            remove_block(a, i);
        }
        return 0;
    }
    return -TR_EINVAL;
}
long tr_arena_available(const struct tr_arena *a)
{
    int i;
    long result = 0;
    if (!a) return -TR_EINVAL;
    for (i = 0; i < a->count; i++) if (!a->blocks[i].used) result += a->blocks[i].length;
    return result;
}
long *tr_calloc(struct tr_arena *a, long count, long width)
{
    long i;
    long words;
    long *result;
    if (count <= 0 || width <= 0 || count > TR_WORD_MAX / width) return 0;
    words = count * width;
    result = tr_alloc(a, words);
    if (result) for (i = 0; i < words; i++) result[i] = 0;
    return result;
}
long *tr_realloc(struct tr_arena *a, long *allocation, long count)
{
    int i;
    long n;
    long old_count = 0;
    long *result;
    if (!allocation) return tr_alloc(a, count);
    if (!a || count < 0 || count > TR_WORD_MAX) return 0;
    for (i = 0; i < a->count; i++) {
        if (a->blocks[i].used && a->storage + a->blocks[i].offset == allocation)
            old_count = a->blocks[i].length;
    }
    if (!old_count) return 0;
    if (!count) { tr_free(a, allocation); return 0; }
    if (old_count == count) return allocation;
    result = tr_alloc(a, count);
    if (!result) return 0;
    for (n = 0; n < old_count && n < count; n++) result[n] = allocation[n];
    tr_free(a, allocation);
    return result;
}
