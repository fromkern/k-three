#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise native kernel number parsing in the T27 VM."""
import json
import unittest
from test_math54 import WideGuest, M, R, W, balanced


class NumberParsing(WideGuest):
    header = 'k3_kstrtox'
    sources = ['kstrtox_native.c', 'math54.c', 'div54.c', 'wire_bits.c']

    def test_native_limits(self):
        for signed, name, record, limit in [(False, 'kstrtoull', '__k3_u54', W-1),
                                             (True, 'kstrtoll', '__k3_s54', W//2)]:
            code = 'int main(void){'+record+' v={3,4};'
            for n in ([limit, -limit, -M-1, 0] if signed else [limit, R, M+1, 0]):
                low, high = balanced(n) if signed else (n % R, n // R)
                suffix = '' if signed else 'UL'
                code += f'if({name}("{n}",10,&v) || v.low!={low}{suffix} || v.high!={high}{suffix})return -1;'
            for n in ([limit+1, -limit-1] if signed else [limit+1]):
                code += f'if({name}("{n}",10,&v)!=-34 || v.low || v.high)return -2;'
            self.execute(code+'return 42;}')

    def test_syntax_and_word_bounds(self):
        code = 'int main(void){long v=0;unsigned long u=0;'
        for text, base, expected in [('+0X2a\n',0,42),('-052',0,-42),('101010',2,42),
                                     ('-0',10,0),('fF',16,255),('0x2a',16,42),
                                     (str(-M),0,-M),(str(M),0,M)]:
            code += f'if(kstrtol({json.dumps(text)},{base},&v) || v!={expected})return -1;'
        for text in ['', ' ', ' 1', '1 ', '1\n\n', '1\r\n', '0x', '09', '++1', '-+1', '+-1', '-']:
            code += f'if(kstrtol({json.dumps(text)},0,&v)!=-22 || v!={M})return -2;'
        for n in [-M-1,M+1]:
            code += f'if(kstrtol("{n}",10,&v)!=-34 || v!={M})return -3;'
        code += f'if(kstrtoul("{R-1}",0,&u) || u!={R-1}UL)return -4;'
        code += f'if(kstrtoul("{R}",10,&u)!=-34 || kstrtoul("-0",0,&u)!=-22 || u!={R-1}UL)return -5;'
        code += 'if(kstrtoul("1",1,&u)!=-22 || kstrtoul("1",17,&u)!=-22)return -6;'
        self.execute(code+'return 42;}')

    def test_wire_limits(self):
        for bits in (8,16,32,64):
            for signed in (False,True):
                kind = ('s' if signed else 'u')+str(bits)
                limit = 2**(bits-int(signed))
                code = 'int main(void){'+kind+' v;'
                for n in ([limit-1,-limit,-1] if signed else [limit-1]):
                    code += f'if(kstrto{kind}("{n}",10,&v))return -1;'
                    for i, octet in enumerate(n.to_bytes(bits//8,'little',signed=signed)):
                        code += f'if(v.octets[{i}]!={octet})return -2;'
                for n in ([limit,-limit-1] if signed else [limit]):
                    code += f'if(kstrto{kind}("{n}",10,&v)!=-34)return -3;'
                    code += ''.join(f'if(v.octets[{i}]!=255)return -4;' for i in range(bits//8))
                self.execute(code+'return 42;}')


if __name__ == '__main__':
    unittest.main(verbosity=2)
