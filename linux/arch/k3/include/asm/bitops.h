/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/bitops.h
 *
 * Bitwise operations and binary flag manipulation for K-Three Linux.
 */

#ifndef _ASM_K3_BITOPS_H
#define _ASM_K3_BITOPS_H

#ifndef __K3_NATIVE_T27__
/* Historical host simulation only; target preprocessing excludes this file. */
#include "host/bitops.h"
#else

#if !defined(__K3_NATIVE_T27__) || __K3_WORD_TRITS__ != 27
#error Native K3 bit operations require the T27 compiler profile
#endif
#ifdef CONFIG_SMP
#error K3 bit operations currently support one reference executor only
#endif
#define K3_FLAGS_PER_WORD 27
/* Logical flags use 0/1 trits. Trit 2 is invalid, not a binary flag.
 * Atomic updates mask/restore local IRQs; they require stable backed supervisor
 * RAM and the control device. __* updates require caller serialization.
 * Scan results count logical trits. Binary wire bitmaps require codecs.
 */
#ifndef __ASSEMBLY__
unsigned long k3_flags_words(unsigned long nbits);
/* Size-bounded scans consume only selected logical cells; unused tail digits
 * may be arbitrary. Standalone flag-word operations keep their stricter
 * canonical-word precondition. */
_Bool k3_test_flag_cell(unsigned long nr,const volatile unsigned long *addr);
void set_bit(unsigned long nr,volatile unsigned long *addr);
_Bool test_and_set_bit(unsigned long nr,volatile unsigned long *addr);
void clear_bit(unsigned long nr,volatile unsigned long *addr);
_Bool test_and_clear_bit(unsigned long nr,volatile unsigned long *addr);
void change_bit(unsigned long nr,volatile unsigned long *addr);
_Bool test_and_change_bit(unsigned long nr,volatile unsigned long *addr);
void __set_bit(unsigned long nr,volatile unsigned long *addr);
_Bool __test_and_set_bit(unsigned long nr,volatile unsigned long *addr);
void __clear_bit(unsigned long nr,volatile unsigned long *addr);
_Bool __test_and_clear_bit(unsigned long nr,volatile unsigned long *addr);
void __change_bit(unsigned long nr,volatile unsigned long *addr);
_Bool __test_and_change_bit(unsigned long nr,volatile unsigned long *addr);
_Bool test_bit(unsigned long nr,const volatile unsigned long *addr);
_Bool test_bit_acquire(unsigned long nr,const volatile unsigned long *addr);
void clear_bit_unlock(unsigned long nr,volatile unsigned long *addr);
void __clear_bit_unlock(unsigned long nr,volatile unsigned long *addr);
_Bool test_and_set_bit_lock(unsigned long nr,volatile unsigned long *addr);
unsigned long __ffs(unsigned long word);
unsigned long __fls(unsigned long word);
unsigned long ffz(unsigned long word);
int ffs(int word);
int fls(unsigned int word);
int fls_long(unsigned long word);
unsigned long hweight_long(unsigned long word);
unsigned long find_next_bit(const unsigned long *addr,unsigned long size,unsigned long start);
unsigned long find_next_zero_bit(const unsigned long *addr,unsigned long size,unsigned long start);
unsigned long find_first_bit(const unsigned long *addr,unsigned long size);
unsigned long find_first_zero_bit(const unsigned long *addr,unsigned long size);
#endif
#endif /* native T27 / host reference */
#endif /* _ASM_K3_BITOPS_H */
