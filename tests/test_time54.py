#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""T27 Linux time operations checked against arbitrary precision integers."""
import random
import unittest
from test_math54 import WideGuest, R, M, W, assign, check

N = 10**9
MAX = W//2
LIMIT = MAX//N
SET = LIMIT-30*365*86400


def stamp(name, sec, ns):
    return assign(name+'.tv_sec', sec) + f'{name}.tv_nsec={ns};'


def verify(name, sec, ns):
    return check(name+'.tv_sec', sec) + f'if({name}.tv_nsec!={ns})return -3;'


class Time54(WideGuest):
    header = 'k3_ktime'
    sources = WideGuest.sources + ['time54.c', 'ktime.c']
    start = 'struct timespec64 a,b;time64_t s,t;timeu64_t u;int main(void){'

    def test_floor_and_saturation(self):
        rng = random.Random(5409)
        values = [0,1,-1,-N,-N-1,N-1,M,-M-1,-MAX,MAX]
        values += [v*N+x for v in [LIMIT,-LIMIT] for x in [-1,0,1]]
        values += [rng.randint(-MAX,MAX) for _ in range(8)]
        code = self.start
        for value in values:
            sec, ns = divmod(value,N)
            code += assign('s',value)+'k3_ns_to_timespec64(&s,&a);'+verify('a',sec,ns)
            expected = MAX if sec>=LIMIT else -MAX if sec<=-LIMIT else value
            code += 'k3_timespec64_to_ns(&a,&t);'+check('t',expected)
        self.execute(code+'return 42;}')

    def test_order_and_validity(self):
        code = self.start
        for sec,ns in [(0,0),(0,-1),(0,N),(-1,N-1),(M+1,0),(LIMIT,0),
                       (LIMIT-1,N-1),(SET-1,1),(SET,1),(MAX,0),(-MAX,0)]:
            code += stamp('a',sec,ns)
            valid = sec>=0 and 0<=ns<N
            for op,expected in [('valid',valid),('valid_strict',valid and sec<LIMIT),
                                ('valid_settod',valid and sec<SET),('is_epoch',sec==ns==0)]:
                code += f'if(timespec64_{op}(&a)!={int(expected)})return -4;'
        for a,b in [((-MAX,0),(MAX,0)),((M+1,0),(M,N-1)),((-1,9),(-1,1)),((0,0),(0,0))]:
            code += stamp('a',*a)+stamp('b',*b)
            order = a[1]-b[1] if a[0]==b[0] else (a>b)-(a<b)
            code += f'if(timespec64_compare(&a,&b)!={order} || timespec64_equal(&a,&b)!={int(a==b)})return -5;'
        self.execute(code+'return 42;}')

    def test_checked_normalization_and_natural_increment(self):
        code = self.start
        for sec,ns in [(1,-1),(M,-MAX),(-MAX,-1),(MAX,N),(0,MAX)]:
            result,rem = divmod(ns,N)
            fits = abs(sec+result)<=MAX
            code += stamp('a',sec,9)+assign('s',ns)
            code += f'if(k3_set_normalized_timespec64(&a,&a.tv_sec,&s)!={int(fits)})return -6;'
            code += verify('a',sec+result,rem) if fits else verify('a',sec,9)
        for sec,ns in [(-1,1),(M,R),(0,W-1),(MAX,1),(MAX-1,N)]:
            delta,rem = divmod(ns+N-1,N)
            fits = sec+delta<=MAX
            code += stamp('a',sec,N-1)+f'u.low={ns%R}UL;u.high={ns//R}UL;'
            code += f'if(k3_timespec64_add_ns(&a,&u)!={int(fits)})return -7;'
            code += verify('a',sec+delta,rem) if fits else verify('a',sec,N-1)
        self.execute(code+'return 42;}')

    def test_carry_borrow_and_safe_add(self):
        code = self.start
        for a,b in [((MAX,0),(-1,1)),((-MAX,1),(-1,N-1)),((MAX,N-1),(0,1)),
                    ((M,N-1),(0,1)),((0,0),(1,1)),((-MAX,0),(MAX,N-1))]:
            for op,sign in [('add',1),('sub',-1)]:
                sec,ns = divmod(a[0]*N+a[1]+sign*(b[0]*N+b[1]),N)
                fits = abs(sec)<=MAX
                code += stamp('a',*a)+stamp('b',*b)
                code += f'if(k3_timespec64_{op}(&a,&b,&b)!={int(fits)})return -8;'
                code += verify('b',sec,ns) if fits else verify('b',*b)
        for sec in [0,MAX]:
            code += stamp('a',sec,N-1)+stamp('b',0,2)+'k3_timespec64_add_safe(&a,&b,&a);'
            code += verify('a',MAX,0) if sec else verify('a',1,1)
        self.execute(code+'return 42;}')

    def test_ktime_intervals(self):
        code = self.start
        for value in [-MAX,-1000001,-999,0,1000,MAX]:
            code += assign('s',value)+stamp('a',4,2)
            code += f'if(k3_ktime_to_timespec64_cond(&s,&a)!={int(value!=0)})return -9;'
            code += verify('a',*divmod(value,N)) if value else verify('a',4,2)
            for unit,scale in [('ms',1000000),('us',1000)]:
                q = (abs(value)//scale)*(-1 if value<0 else 1)
                code += f'k3_ktime_to_{unit}(&s,&t);'+check('t',q)
        for a,b in [(MAX,1),(M,1),(-1,2),(0,0)]:
            code += assign('s',a)+assign('t',b)
            code += f'if(k3_ktime_after(&s,&t)!={int(a>b)})return -10;'
            code += 'k3_ktime_add_safe(&s,&t,&s);'+check('s',MAX if a<0 else min(MAX,a+b))
        self.execute(code+'return 42;}')

    def test_invalid_fraction_traps(self):
        self.execute(self.start+stamp('a',0,-1)+'k3_timespec64_to_ns(&a,&s);return 42;}',False)


class TimeWire(WideGuest):
    header = 'k3_time_wire'
    sources = WideGuest.sources + ['wire_bits.c', 'time_wire.c']

    def test_signed_external_field(self):
        code = '__s64 field;time64_t s,t;int main(void){'
        for value in [-2**63,-2**63+1,-R,-2**32,-1,0,1,2**32-1,R,2**63-1]:
            code += assign('s',value)+'if(!k3_time_encode_le64(&s,&field))return -1;'
            for i,octet in enumerate(value.to_bytes(8,'little',signed=True)):
                code += f'if(field.octets[{i}]!={octet})return -3;'
            code += 'if(!k3_time_decode_le64(&field,&t))return -4;'+check('t',value)
        self.execute(code+'return 42;}')

    def test_range_and_octet_rejection_preserve_output(self):
        code = '__s64 field;time64_t s;int main(void){'
        for i in range(8):
            code += f'field.octets[{i}]={i};'
        for value in [-MAX,-2**63-1,2**63,MAX]:
            code += assign('s',value)+'if(k3_time_encode_le64(&s,&field))return -1;'
            for i in range(8):
                code += f'if(field.octets[{i}]!={i})return -3;'
        for i in range(8):
            code += f'field.octets[{i}]=256;if(k3_time_decode_le64(&field,&s))return -4;'
            code += check('s',MAX)+f'field.octets[{i}]=0;'
        self.execute(code+'return 42;}')


if __name__ == '__main__':
    unittest.main(verbosity=2)
