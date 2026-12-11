/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_FIND_H
#define K3_NATIVE_FIND_H
#include <asm/bitops.h>
/* Logical 0/1 trit bitmaps, including tails crossing 27-trit words.
 * No CPU binary complement, binary word width or byte order is assumed. */
unsigned long find_next_and_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long start);
unsigned long find_next_andnot_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long start);
unsigned long find_next_or_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long start);
unsigned long find_first_and_bit(const unsigned long *a,const unsigned long *b,unsigned long size);
unsigned long find_first_andnot_bit(const unsigned long *a,const unsigned long *b,unsigned long size);
unsigned long find_first_and_and_bit(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long size);
unsigned long find_nth_bit(const unsigned long *a,unsigned long size,unsigned long nth);
unsigned long find_nth_and_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long nth);
unsigned long find_nth_and_andnot_bit(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long size,unsigned long nth);
unsigned long find_last_bit(const unsigned long *a,unsigned long size);
/* Binary little-endian storage is an explicit octet boundary. The buffer
 * must back ceil(size/8) cells; a visited non-octet cell traps. */
unsigned long find_next_bit_le(const void *a,unsigned long size,unsigned long start);
unsigned long find_next_zero_bit_le(const void *a,unsigned long size,unsigned long start);
unsigned long find_first_zero_bit_le(const void *a,unsigned long size);
#endif
