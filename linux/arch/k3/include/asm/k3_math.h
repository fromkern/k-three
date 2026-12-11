/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_MATH_H
#define K3_NATIVE_MATH_H
unsigned long k3_ilog2(unsigned long value);
unsigned long k3_order_base_2(unsigned long value);
_Bool is_power_of_2(unsigned long value);
unsigned long roundup_pow_of_two(unsigned long value);
unsigned long rounddown_pow_of_two(unsigned long value);
/* Integer base-2 mathematics over native natural values, not bitmask scans. */
#define K3_CONST_ILOG2(n) ((unsigned long)(n)>=2097152UL ? ((unsigned long)(n)>=4294967296UL ? ((unsigned long)(n)>=137438953472UL ? ((unsigned long)(n)>=1099511627776UL ? ((unsigned long)(n)>=2199023255552UL ? ((unsigned long)(n)>=4398046511104UL ? 42 : 41) : 40) : ((unsigned long)(n)>=274877906944UL ? ((unsigned long)(n)>=549755813888UL ? 39 : 38) : 37)) : ((unsigned long)(n)>=17179869184UL ? ((unsigned long)(n)>=34359738368UL ? ((unsigned long)(n)>=68719476736UL ? 36 : 35) : 34) : ((unsigned long)(n)>=8589934592UL ? 33 : 32))) : ((unsigned long)(n)>=67108864UL ? ((unsigned long)(n)>=536870912UL ? ((unsigned long)(n)>=1073741824UL ? ((unsigned long)(n)>=2147483648UL ? 31 : 30) : 29) : ((unsigned long)(n)>=134217728UL ? ((unsigned long)(n)>=268435456UL ? 28 : 27) : 26)) : ((unsigned long)(n)>=8388608UL ? ((unsigned long)(n)>=16777216UL ? ((unsigned long)(n)>=33554432UL ? 25 : 24) : 23) : ((unsigned long)(n)>=4194304UL ? 22 : 21)))) : ((unsigned long)(n)>=1024UL ? ((unsigned long)(n)>=32768UL ? ((unsigned long)(n)>=262144UL ? ((unsigned long)(n)>=524288UL ? ((unsigned long)(n)>=1048576UL ? 20 : 19) : 18) : ((unsigned long)(n)>=65536UL ? ((unsigned long)(n)>=131072UL ? 17 : 16) : 15)) : ((unsigned long)(n)>=4096UL ? ((unsigned long)(n)>=8192UL ? ((unsigned long)(n)>=16384UL ? 14 : 13) : 12) : ((unsigned long)(n)>=2048UL ? 11 : 10))) : ((unsigned long)(n)>=32UL ? ((unsigned long)(n)>=128UL ? ((unsigned long)(n)>=256UL ? ((unsigned long)(n)>=512UL ? 9 : 8) : 7) : ((unsigned long)(n)>=64UL ? 6 : 5)) : ((unsigned long)(n)>=4UL ? ((unsigned long)(n)>=8UL ? ((unsigned long)(n)>=16UL ? 4 : 3) : 2) : ((unsigned long)(n)>=2UL ? 1 : 0)))))
#define ilog2(n) (__builtin_constant_p(n) ? K3_CONST_ILOG2(n) : k3_ilog2(n))
#define const_ilog2(n) K3_CONST_ILOG2(n)
#define order_base_2(n) (__builtin_constant_p(n) ? ((unsigned long)(n)<=1UL ? 0 : K3_CONST_ILOG2((unsigned long)(n)-1UL)+1) : k3_order_base_2(n))
#endif
