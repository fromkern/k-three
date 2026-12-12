#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native wide arithmetic against Python integers, without binary ABI helpers."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2;W=R*R
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class WideGuest(unittest.TestCase):
    header = 'k3_math54'
    sources = ['math54.c', 'div54.c']
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,source,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-math54-') as directory:
            work=Path(directory);unit=work/'probe.c';unit.write_text(f'#include <asm/{self.header}.h>\n'+source);objects=[]
            for i,path in enumerate([unit]+[ROOT/'linux/arch/k3/lib'/name for name in self.sources]):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),path,'-o',obj]);objects.append(obj)
            entry=work/'entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n');start=work/'entry.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
def balanced(value):
    high, low = divmod(value + M, R)
    return low - M, high

def assign(name, value):
    low, high = balanced(value)
    return f'{name}.low={low};{name}.high={high};'

def check(name, value):
    low, high = balanced(value)
    return f'if({name}.low!={low} || {name}.high!={high})return -2;'

class Scale(WideGuest):
    header = 'k3_scale'
    sources = ['scale.c', 'math54.c', 'div54.c']

    def test_full_domain_scaling_and_ranges(self):
        pairs = [(0, R-1), (R-1, 0), (R-1, R-1), (M, 27), (M+1, 27), (R-1, 3)]
        code = 'int main(void){'
        for x, y in pairs:
            code += f'if(reciprocal_scale({x}UL,{y}UL)!={x*y//R}UL)return -1;'
        for v, start, length in [(0,R-1,2),(0,R-1,1),(M+1,M,2),(M,M,0)]:
            code += f'if(k3_in_range27({v}UL,{start}UL,{length}UL)!={int((v-start)%R<length)})return -2;'
        for i, (v, start, length) in enumerate([(0,W-1,2),(0,W-1,1),(R,R-1,1),(R,R-1,2),(R-1,R,W-1)]):
            for name, n in [('v',v),('s',start),('l',length)]:
                code += f'__k3_u54 {name}{i}={{{n%R}UL,{n//R}UL}};'
            code += f'if(k3_in_range54(&v{i},&s{i},&l{i})!={int((v-start)%W<length)})return -3;'
        self.execute(code+'return 42;}')

    def test_modular_powers(self):
        code = 'int main(void){'
        for i, (n, exponent) in enumerate([(0,0),(0,42),(R-1,2),(W-1,3),(R+1,27),(2,M+1)]):
            expected = pow(n, exponent, W)
            code += f'__k3_u54 base{i}={{{n%R}UL,{n//R}UL}};'
            call = f'k3_pow54(&base{i},{exponent}U)' if n >= R else f'int_pow({n}UL,{exponent}U)'
            code += f'__k3_u54 value{i}={call};'
            code += f'if(value{i}.low!={expected%R}UL || value{i}.high!={expected//R}UL)return -1;'
        self.execute(code+'return 42;}')

    def test_decimal_width_and_bounds(self):
        code = """int main(void){
 char buf[28];buf[0]='?';buf[27]='!';
 __k3_u54 value={7625597484986UL,7625597484986UL};
 if(k3_num_to_str54(buf,25,&value,0) || buf[0]!='?')return -1;
 if(num_to_str(buf,3,42,4) || buf[0]!='?')return -2;
 if(num_to_str(buf,3,0,3)!=3 || buf[0]!=' ' || buf[1]!=' ' || buf[2]!='0')return -3;
 if(k3_num_to_str54(buf,27,&value,27)!=27 || buf[27]!='!')return -4;
 """
        for i,c in enumerate(f'{W-1:27d}'):
            code += f"if(buf[{i}]!='{c}')return -5;"
        self.execute(code+'return 42;}')

    def test_integer_roots(self):
        import math
        code = 'int main(void){'
        for i,n in enumerate((0,1,8,9,R-1,R,(M+1)**2-1,(M+1)**2,W-1)):
            code += f'__k3_u54 a{i}={{{n%R}UL,{n//R}UL}};'
            expr = f'int_sqrt({n}UL)' if n < R else f'k3_sqrt54(&a{i})'
            code += f'if({expr}!={math.isqrt(n)}UL)return -1;'
        self.execute(code+'return 42;}')


class Math54(WideGuest):
    def test_signed_combination_and_order(self):
        bound = W//2
        rng = random.Random(5401)
        pairs = [(bound,1),(-bound,-1),(bound,R),(-bound,-R),(M,1),
                 (-M,-1),(0,0),(M+1,-M),(bound,bound),(-bound,bound)]
        pairs += [(rng.randint(-bound,bound),rng.randint(-bound,bound)) for _ in range(8)]
        for sub in [0,1]:
            code = '__k3_s54 a,b;int main(void){'
            for a,b in pairs:
                code += assign('a',a)+assign('b',b)
                code += f'if(k3_s54_compare(&a,&b)!={(a>b)-(a<b)})return -3;'
                for trit in [-1,0,1]:
                    result = a + (-b if sub else b) + trit
                    fits = abs(result)<=bound
                    code += assign('a',a)
                    code += f'if(k3_s54_combine(&a,&b,{sub},{trit},&a)!={int(fits)})return -1;'
                    code += check('a',result if fits else a)
            self.execute(code+'return 42;}')
        self.execute('__k3_s54 a;int main(void){k3_s54_combine(&a,&a,0,2,&a);return 42;}',False)

    def test_magnitude_limit(self):
        for low, high in [(M+1,M),(0,M+1)]:
            self.execute('__k3_s54 s;__k3_u54 u;int main(void){'
                         f'u.low={low}UL;u.high={high}UL;'
                         'k3_s54_from_magnitude(&u,1,&s);return 42;}', False)

    def multiply_vectors(self,vectors):
        code='__k3_u54 a,b,c,out;int main(void){'
        for a,b,c,s in vectors:
            for name,n in [('a',a),('b',b),('c',c)]:code+=f'{name}.low={n%R}UL;{name}.high={n//R}UL;'
            value=(a*b+c)//3**s if s<108 else 0;fits=value<W
            code+='out.low=17;out.high=19;'
            code+=f'if(k3_u54_muladd_shr(&a,&b,&c,{s}UL,&out)!={int(fits)})return -1;'
            lo,hi=(value%R,value//R) if fits else (17,19)
            code+=f'if(out.low!={lo}UL || out.high!={hi}UL)return -2;'
        self.execute(code+'return 42;}')
    def test_full_product_add_and_truncating_ternary_shifts(self):
        rng=random.Random(540108)
        values=[0,1,2,M,R-1,R,R+1,W-1]
        vectors=[(a,b,0,s) for a,b,s in [(W-1,W-1,0),(W-1,W-1,54),(W-1,W-1,53),(W-1,W-1,108),(1,1,0),(R-1,R-1,0),(R,R,1)]]
        vectors += [(rng.choice(values),rng.choice(values),rng.randrange(W),s) for s in [0,1,8,9,10,26,27,28,53,54,55,80,81,107,108,R-1]]
        self.multiply_vectors(vectors)
    def test_round_trip_all_chunk_carries_and_operand_aliasing(self):
        values=[0,1,9841,9842,19682,19683,M,M+1,R-1,R,R+1,W-1]
        code='__k3_u54 a,b,c;int main(void){b.low=1;b.high=0;c.low=0;c.high=0;'
        for n in values:
            code+=f'a.low={n%R}UL;a.high={n//R}UL;if(!k3_u54_muladd_shr(&a,&b,&c,0,&a))return -1;'
            code+=f'if(a.low!={n%R}UL || a.high!={n//R}UL)return -2;'
        code+=f'a.low={R-1}UL;a.high={R-1}UL;b.low=1;b.high=0;c.low=1;c.high=0;'
        code+='if(k3_u54_muladd_shr(&a,&b,&c,0,&a))return -3;'
        code+=f'if(a.low!={R-1}UL || a.high!={R-1}UL)return -4;'
        code+='if(!k3_u54_muladd_shr(&a,&b,&c,1,&c))return -5;'
        code+=f'if(c.low!=0 || c.high!={R//3}UL)return -6;return 42;}}'
        self.execute(code)
    def test_full_product_division_against_integer_oracle(self):
        rng=random.Random(5410854)
        vectors=[(W-1,W-1,W-1),(W-1,W-1,1),(R,R,R),(0,W-1,1),(W-1,2,3)]
        vectors += [(rng.randrange(W),rng.randrange(W),rng.randrange(1,W)) for _ in range(16)]
        code='__k3_u54 a,b,d,out;int main(void){'
        for a,b,d in vectors:
            for name,value in [('a',a),('b',b),('d',d)]:code+=f'{name}.low={value%R}UL;{name}.high={value//R}UL;'
            value=a*b//d;fits=value<W
            code+='out.low=17;out.high=19;'
            code+=f'if(k3_u54_muldiv(&a,&b,&d,&out)!={int(fits)})return -1;'
            lo,hi=(value%R,value//R) if fits else (17,19)
            code+=f'if(out.low!={lo}UL || out.high!={hi}UL)return -2;'
            code+=f'if(k3_u54_muldiv(&a,&b,&d,&d)!={int(fits)})return -3;'
            if fits:code+='if(d.low!=out.low || d.high!=out.high)return -4;'
            else:code+=f'if(d.low!={d%R}UL || d.high!={d//R}UL)return -5;'
        self.execute(code+'return 42;}')
    def test_rounding_without_overflow_and_output_aliases(self):
        pairs=[(0,1),(1,2),(2,3),(3,2),(W-1,1),(W-1,2),(W-1,W-1),(W-2,W-1),(R+1,R),(R,R+1)]
        code='__k3_u54 n,d,out;int main(void){'
        for n,d in pairs:
            for mode in range(3):
                q,r=divmod(n,d);value=q+(r!=0 if mode==1 else 2*r>=d if mode==2 else 0)
                code+=f'n.low={n%R}UL;n.high={n//R}UL;d.low={d%R}UL;d.high={d//R}UL;'
                code+=f'k3_u54_div_round(&n,&d,{mode},&out);'
                code+=f'if(out.low!={value%R}UL || out.high!={value//R}UL)return -1;'
                code+=f'k3_u54_div_round(&n,&d,{mode},&n);if(n.low!=out.low || n.high!=out.high)return -2;'
        self.execute(code+'return 42;}')
    def test_invalid_divisors_and_modes_trap(self):
        for action in ['k3_u54_muldiv(&a,&b,&d,&out);','k3_u54_div_round(&a,&d,K3_DIV_DOWN,&out);','d.low=1;k3_u54_div_round(&a,&d,3,&out);']:
            self.execute('__k3_u54 a,b,d,out;int main(void){a.low=1;a.high=0;b.low=1;b.high=0;d.low=0;d.high=0;'+action+'return 42;}',False)
    def test_legacy_value_apis_and_format_records_reject(self):
        names=['div_u64','div64_u64_rem','__iter_div_u64_rem','mul_u64_u32_add_u64_shr','mul_u64_u64_div_u64','DIV_U64_ROUND_UP','roundup_u64']
        with tempfile.TemporaryDirectory(prefix='k3-math54-reject-') as directory:
            work=Path(directory)
            for name in names:
                unit=work/'probe.c';unit.write_text('#include <asm/k3_math64_port.h>\nint main(void){return '+name+'(1,1);}')
                output=work/'probe.s';output.write_text('preserve')
                p=self.tool([ROOT/'tools/k3-linux-cc','-S','-I'+str(ROOT/'linux/arch/k3/include'),unit,'-o',output],False)
                self.assertIn('math64: port '+name,p.stderr);self.assertEqual(output.read_text(),'preserve')
            unit.write_text('#include <asm/k3_math64_port.h>\n__u64 binary;__k3_u54 native;int main(void){return k3_u54_muldiv(&binary,&native,&native,&native);}')
            p=self.tool([ROOT/'tools/k3-linux-cc','-S','-I'+str(ROOT/'linux/arch/k3/include'),unit,'-o',output],False)
            self.assertIn('incompatible argument',p.stderr);self.assertEqual(output.read_text(),'preserve')
if __name__=='__main__':unittest.main(verbosity=2)
