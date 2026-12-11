/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_math.h>
unsigned long k3_ilog2(unsigned long value){unsigned long order=0;while(value>1UL){value/=2UL;order++;}return order;}
unsigned long k3_order_base_2(unsigned long value){if(value<=1UL)return 0;return k3_ilog2(value-1UL)+1UL;}
_Bool is_power_of_2(unsigned long value){if(!value)return 0;while(value%2UL==0)value/=2UL;return value==1UL;}
unsigned long rounddown_pow_of_two(unsigned long value){if(!value)__builtin_trap();unsigned long p=1;while(value>1UL){value/=2UL;p*=2UL;}return p;}
unsigned long roundup_pow_of_two(unsigned long value){if(value<=1UL)return 1;unsigned long p=rounddown_pow_of_two(value);if(p==value)return p;if(p>3812798742493UL)__builtin_trap();return p*2UL;}
