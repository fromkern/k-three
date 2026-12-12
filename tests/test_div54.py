#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native 54-trit division against independent arbitrary-precision arithmetic."""
from pathlib import Path
import os, random, subprocess, sys, tempfile, unittest
ROOT = Path(__file__).resolve().parents[1]
ASM = os.environ.get('K3ASM', str(ROOT/'build/k3asm'))
VM = os.environ.get('K3VM', str(ROOT/'build/k3vm'))
R = 3**27
M = (R-1)//2
class Division54(unittest.TestCase):
    def execute(self, source, good=True):
        with tempfile.TemporaryDirectory(prefix='k3-div54-') as directory:
            work=Path(directory); unit=work/'probe.c';unit.write_text(source)
            objects=[]
            for i,path in enumerate([unit,ROOT/'linux/arch/k3/lib/div54.c']):
                obj=work/f'unit{i}.o'
                self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',
                    '-I'+str(ROOT/'linux/arch/k3/include'),path,'-o',obj]);objects.append(obj)
            entry=work/'entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
            start=work/'start.o';self.run_tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'image.k3b'
                self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                result=self.run_tool([VM,'--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
                else:self.assertEqual(result.returncode,2);self.assertIn('reason=explicit',result.stdout)
    def run_tool(self, command, good=True):
        result=subprocess.run(list(map(str,command)),text=True,capture_output=True,timeout=180)
        self.assertEqual(result.returncode==0,good,(command,result.stdout,result.stderr));return result
    def vectors(self, signed):
        rng=random.Random(540027+signed);limit=(R*R-1)//2 if signed else R*R-1
        values=[0,1,2,M,R-1,R,R+1,limit]
        if signed:values += [-1,-M,-R,-limit]
        pairs=[(n,d) for n in values for d in values if d]
        pairs += [(rng.randint(-limit if signed else 0,limit),rng.randint(1,limit)*(-1 if signed and rng.randrange(2) else 1)) for _ in range(32)]
        def limbs(x):
            low=(x+M)%R-M if signed else x%R
            return [low,(x-low)//R]
        arrays={key:[] for key in ['num','den','quot','rem']}
        for n,d in pairs:
            q=(abs(n)//abs(d))*(-1 if (n<0)!=(d<0) else 1);r=n-q*d
            for name,value in [('num',n),('den',d),('quot',q),('rem',r)]:arrays[name]+=limbs(value)
        kind='s' if signed else 'u';scalar='int' if signed else 'unsigned long'
        code='#include <asm/k3_div54.h>\n'
        for name,values in arrays.items():code+=scalar+' '+name+'['+str(len(values))+']={'+','.join(str(v)+('' if signed else 'UL') for v in values)+'};\n'
        code+=f'__k3_{kind}54 n,d,q,r;int main(void){{int i=0;while(i<{len(pairs)}){{\n'
        code+='n.low=num[i*2];n.high=num[i*2+1];d.low=den[i*2];d.high=den[i*2+1];\n'
        code+=f'k3_{kind}54_divmod(&n,&d,&q,&r);\n'
        code+='if(q.low!=quot[i*2] || q.high!=quot[i*2+1] || r.low!=rem[i*2] || r.high!=rem[i*2+1])return -1;\n'
        code+=f'k3_{kind}54_divmod(&n,&d,&n,&d);\n'
        code+='if(n.low!=q.low || n.high!=q.high || d.low!=r.low || d.high!=r.high)return -2;i++;}return 42;}\n'
        self.execute(code)
    def test_full_108_trit_dividend_and_overflow_preservation(self):
        rng=random.Random(108054);W=R*R;vectors=[(0,0,1),(W-1,W-1,W-1),(W-2,W-1,W-1),(1,0,2),(0,W-1,1)]
        vectors += [(rng.randrange(W),rng.randrange(W),rng.randrange(1,W)) for _ in range(16)]
        code='#include <asm/k3_div54.h>\n__k3_u54 h,n,d,q,r;int main(void){'
        for hi,lo,den in vectors:
            for name,value in [('h',hi),('n',lo),('d',den)]:code+=f'{name}.low={value%R}UL;{name}.high={value//R}UL;'
            quot,rem=divmod(hi*W+lo,den);fits=quot<W
            code+='q.low=17;q.high=19;r.low=23;r.high=29;'
            code+=f'if(k3_u108_divmod(&h,&n,&d,&q,&r)!={int(fits)})return -1;'
            qlo,qhi=(quot%R,quot//R) if fits else (17,19)
            rlo,rhi=(rem%R,rem//R) if fits else (23,29)
            code+=f'if(q.low!={qlo}UL || q.high!={qhi}UL || r.low!={rlo}UL || r.high!={rhi}UL)return -2;'
            code+=f'if(k3_u108_divmod(&h,&n,&d,&h,&n)!={int(fits)})return -3;'
            if fits:code+='if(h.low!=q.low || h.high!=q.high || n.low!=r.low || n.high!=r.high)return -4;'
        self.execute(code+'return 42;}')

    def test_unsigned_full_native_domain_and_aliasing(self):self.vectors(False)
    def test_signed_balanced_limbs_truncate_toward_zero(self):self.vectors(True)
    def test_do_div_evaluates_lvalue_and_divisor_once(self):
        self.execute('''#include <asm/k3_div54.h>
__k3_u54 value;int calls;
__k3_u54 *number(void){calls++;return &value;}
unsigned long divisor(void){calls++;return 7625597484986UL;}
int main(void){value.low=7625597484986UL;value.high=7625597484986UL;
unsigned long r=do_div(*number(),divisor());
if(calls!=2 || value.low!=1 || value.high!=1 || r!=0)return -1;return 42;}
''')
    def test_binary_field_cannot_be_passed_as_native_wide_number(self):
        with tempfile.TemporaryDirectory(prefix='k3-div54-invalid-') as directory:
            unit=Path(directory)/'invalid.c';output=Path(directory)/'invalid.o'
            unit.write_text('#include <asm/k3_div54.h>\n__u64 wire;int main(void){do_div(wire,2);return 42;}')
            output.write_bytes(b'preserve')
            result=self.run_tool([ROOT/'tools/k3-linux-cc','-c','-I'+str(ROOT/'linux/arch/k3/include'),unit,'-o',output],False)
            self.assertIn('argument',result.stderr)
            self.assertEqual(output.read_bytes(),b'preserve')
    def test_zero_divisors_trap(self):
        for kind in ['u','s']:
            self.execute('#include <asm/k3_div54.h>\n'+f'__k3_{kind}54 n,d,q,r;int main(void){{n.low=1;k3_{kind}54_divmod(&n,&d,&q,&r);return 42;}}',False)
if __name__=='__main__':unittest.main(verbosity=2)
