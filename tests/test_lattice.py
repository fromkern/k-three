#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Test genuine native trit-lattice C operators, not binary bitwise emulation."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativeLattice(unittest.TestCase):
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,body,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-linux-bitmap-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text(''+body)
            objects=[]
            units=[source]
            for i,unit in enumerate(units):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'start.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n');start=work/'start.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
    def test_runtime_and_constant_expressions_match_trit_oracle(self):
        def digits(n):
            result=[]
            for _ in range(27):
                d=n%3
                if d==2:d=-1
                result.append(d);n=(n-d)//3
            return result
        def oracle(a,b,op):return sum(op(x,y)*3**i for i,(x,y) in enumerate(zip(digits(a),digits(b))))
        rng=random.Random(270022);values=[-M,-M+1,-2,-1,0,1,2,M-1,M]
        pairs=[(a,b) for a in values for b in values]+[(rng.randint(-M,M),rng.randint(-M,M)) for _ in range(40)]
        arrays={n:[] for n in ['left','right','minimum','maximum']};code=''
        for i,(a,b) in enumerate(pairs):
            mn=oracle(a,b,min);mx=oracle(a,b,max)
            for n,v in [('left',a),('right',b),('minimum',mn),('maximum',mx)]:arrays[n].append(v)
            code+=f'_Static_assert((({a}) & ({b}))==({mn}),"native AND constant");\n'
            code+=f'_Static_assert((({a}) | ({b}))==({mx}),"native OR constant");\n'
        for name,values in arrays.items():code+='int '+name+'['+str(len(values))+']={'+','.join(map(str,values))+'};\n'
        code+='int main(void){int i=0;while(i<'+str(len(pairs))+'){if((left[i]&right[i])!=minimum[i] || (left[i]|right[i])!=maximum[i])return -1;i++;}return 42;}'
        self.execute(code)
    def test_precedence_address_of_compounds_and_natural_types(self):
        self.execute("""enum { CLAIMED=1|3 };unsigned long flag=CLAIMED;int calls;int slot[2];
int *address(void){calls++;return &slot[0];}
int six(int a,int b,int c,int d,int e,int f){return a+b+c+d+e+f;}
int main(void){int a=3,b=3;
if((a&b==3)!=0 || ((a&b)==3)!=1 || CLAIMED!=4)return -1;
*address()|=3;if(calls!=1 || slot[0]!=3)return -2;
*address()|=1;if(calls!=2 || slot[0]!=4)return -3;
*address()&=3;if(calls!=3 || slot[0]!=3)return -4;
unsigned long x=7625597484986UL;
_Static_assert(__builtin_types_compatible_p(__typeof__(x|1UL),unsigned long),"native natural result");
if((x|1UL)!=1UL || (x&1UL)!=7625597484986UL || (flag&3UL)!=3UL)return -5;
if(six(10,10,10,10,1|3,-2)!=42)return -6;
return 42;}""")
    def test_invalid_operands_preserve_outputs(self):
        cases=['int main(void){int a;return &a | 1;}',
               'int main(void){int a;int *p=&a;p&=1;return 42;}',
               'struct S{int a;};int main(void){struct S a,b;return a|b;}',
               'int main(void){return ~0;}',
               'int main(void){return 1^2;}']
        with tempfile.TemporaryDirectory(prefix='k3-lattice-invalid-') as directory:
            work=Path(directory)
            for i,body in enumerate(cases):
                source=work/f'{i}.c';source.write_text(body);out=work/f'{i}.s';out.write_text('preserve')
                self.tool([os.environ.get('K3CC',str(ROOT/'build/k3cc')),source,'-o',out],False)
                self.assertEqual(out.read_text(),'preserve')
if __name__=='__main__':unittest.main(verbosity=2)
