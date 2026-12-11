/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_LINUX_BITMAP_H
#define K3_NATIVE_LINUX_BITMAP_H
#include <asm/bitops.h>
#include <asm/k3_find.h>
#include <asm/types.h>
/* Boolean flags occupy 0/1 natural trits. Tail digits are ignored by queries;
 * core output operations clear tails, except fill/copy which cover full words.
 * Callers supply stable backed buffers and serialize writes. Exact aliases are
 * supported for core operations; partial buffer overlaps trap before writes,
 * except cut, which supports the upstream memmove overlap contract. */
#define BITMAP_FIRST_WORD_MASK(start) (3812798742493UL-((1UL<<((start)%27))-1UL)/2UL)
#define BITMAP_LAST_WORD_MASK(nbits) (((1UL<<(27-((27-(nbits)%27)%27)))-1UL)/2UL)
#define bitmap_size(nbits) (__builtin_constant_p(nbits) ? ((unsigned long)(nbits)/27+((unsigned long)(nbits)%27!=0)) : k3_flags_words(nbits))
unsigned long k3_flags_words(unsigned long nbits);
void bitmap_zero(unsigned long *dst,unsigned int nbits);
void bitmap_fill(unsigned long *dst,unsigned int nbits);
void bitmap_copy(unsigned long *dst,const unsigned long *src,unsigned int nbits);
void bitmap_copy_clear_tail(unsigned long *dst,const unsigned long *src,unsigned int nbits);
void bitmap_copy_and_extend(unsigned long *dst,const unsigned long *src,unsigned int count,unsigned int size);
_Bool bitmap_and(unsigned long *dst,const unsigned long *a,const unsigned long *b,unsigned int nbits);
void bitmap_or(unsigned long *dst,const unsigned long *a,const unsigned long *b,unsigned int nbits);
void bitmap_xor(unsigned long *dst,const unsigned long *a,const unsigned long *b,unsigned int nbits);
_Bool bitmap_andnot(unsigned long *dst,const unsigned long *a,const unsigned long *b,unsigned int nbits);
void bitmap_complement(unsigned long *dst,const unsigned long *src,unsigned int nbits);
_Bool bitmap_equal(const unsigned long *a,const unsigned long *b,unsigned int nbits);
_Bool bitmap_or_equal(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned int nbits);
_Bool bitmap_intersects(const unsigned long *a,const unsigned long *b,unsigned int nbits);
_Bool bitmap_subset(const unsigned long *a,const unsigned long *b,unsigned int nbits);
_Bool bitmap_empty(const unsigned long *a,unsigned int nbits);
_Bool bitmap_full(const unsigned long *a,unsigned int nbits);
unsigned int bitmap_weight(const unsigned long *a,unsigned int nbits);
unsigned long bitmap_weight_and(const unsigned long *a,const unsigned long *b,unsigned int nbits);
unsigned long bitmap_weight_andnot(const unsigned long *a,const unsigned long *b,unsigned int nbits);
void bitmap_set(unsigned long *map,unsigned int start,unsigned int nbits);
void bitmap_clear(unsigned long *map,unsigned int start,unsigned int nbits);
void bitmap_shift_left(unsigned long *dst,const unsigned long *src,unsigned int shift,unsigned int nbits);
void bitmap_shift_right(unsigned long *dst,const unsigned long *src,unsigned int shift,unsigned int nbits);
void bitmap_cut(unsigned long *dst,const unsigned long *src,unsigned int first,unsigned int cut,unsigned int nbits);
void bitmap_replace(unsigned long *dst,const unsigned long *old,const unsigned long *value,const unsigned long *mask,unsigned int nbits);
void bitmap_scatter(unsigned long *dst,const unsigned long *src,const unsigned long *mask,unsigned int nbits);
void bitmap_gather(unsigned long *dst,const unsigned long *src,const unsigned long *mask,unsigned int nbits);
void bitmap_remap(unsigned long *dst,const unsigned long *src,const unsigned long *old,const unsigned long *value,unsigned int nbits);
int bitmap_bitremap(int oldbit,const unsigned long *old,const unsigned long *value,int nbits);
void bitmap_onto(unsigned long *dst,const unsigned long *src,const unsigned long *mask,unsigned int nbits);
void bitmap_fold(unsigned long *dst,const unsigned long *src,unsigned int size,unsigned int nbits);
unsigned long bitmap_read(const unsigned long *map,unsigned long start,unsigned long nbits);
void bitmap_write(unsigned long *map,unsigned long value,unsigned long start,unsigned long nbits);
unsigned long bitmap_get_value8(const unsigned long *map,unsigned long start);
void bitmap_set_value8(unsigned long *map,unsigned long value,unsigned long start);
unsigned long bitmap_find_next_zero_area_off(unsigned long *map,unsigned long size,unsigned long start,unsigned int nr,unsigned long align_mask,unsigned long offset);
unsigned long bitmap_find_next_zero_area(unsigned long *map,unsigned long size,unsigned long start,unsigned int nr,unsigned long align_mask);
int bitmap_find_free_region(unsigned long *map,unsigned int nbits,int order);
int bitmap_allocate_region(unsigned long *map,unsigned int pos,int order);
void bitmap_release_region(unsigned long *map,unsigned int pos,int order);
void bitmap_next_set_region(unsigned long *map,unsigned int *start,unsigned int *end,unsigned int size);
void bitmap_from_arr32(unsigned long *map,const __u32 *wire,unsigned int nbits);
void bitmap_to_arr32(__u32 *wire,const unsigned long *map,unsigned int nbits);
void bitmap_from_arr64(unsigned long *map,const __u64 *wire,unsigned int nbits);
void bitmap_to_arr64(__u64 *wire,const unsigned long *map,unsigned int nbits);
#define __bitmap_equal bitmap_equal
#define __bitmap_or_equal bitmap_or_equal
#define __bitmap_complement bitmap_complement
#define __bitmap_shift_right bitmap_shift_right
#define __bitmap_shift_left bitmap_shift_left
#define __bitmap_and bitmap_and
#define __bitmap_or bitmap_or
#define __bitmap_xor bitmap_xor
#define __bitmap_andnot bitmap_andnot
#define __bitmap_replace bitmap_replace
#define __bitmap_intersects bitmap_intersects
#define __bitmap_subset bitmap_subset
#define __bitmap_weight bitmap_weight
unsigned int __bitmap_weight_and(const unsigned long *a,const unsigned long *b,unsigned int nbits);
unsigned int __bitmap_weight_andnot(const unsigned long *a,const unsigned long *b,unsigned int nbits);
void __bitmap_set(unsigned long *map,unsigned int start,int len);
void __bitmap_clear(unsigned long *map,unsigned int start,int len);
/* By-value binary64 aggregates require an aggregate calling convention. */
#define BITMAP_FROM_U64(...) ({ _Static_assert(0,"use native bitmap_from_arr64 pointer codec"); 0; })
#define bitmap_from_u64(...) BITMAP_FROM_U64(__VA_ARGS__)
#endif
