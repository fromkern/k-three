#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Check real native unsigned operators against arbitrary-precision arithmetic."""
from pathlib import Path
import json
import os
import random
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
R=3**27
MAX=(R-1)//2

class NativeUnsigned(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='k3-unsigned-')
        self.path=Path(self.temporary.name)
    def tearDown(self):self.temporary.cleanup()
    def run_tool(self,command):
        result=subprocess.run(command,capture_output=True,text=True,timeout=120,check=False)
        self.assertEqual(result.returncode,0,(command,result.stdout,result.stderr))
        return result
    def execute(self,source,base=1000000):
        unit=self.path/'unit.c';assembly=self.path/'unit.s';obj=self.path/'unit.k3o'
        image=self.path/'unit.k3b';mapping=self.path/'unit.json'
        unit.write_text(source)
        self.run_tool([CC,'--stack','2000000','--link-symbols',str(unit),'-o',str(assembly)])
        self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
        self.run_tool([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',ASM,'--base',str(base),
                       '--map',str(mapping),'-o',str(image),str(obj)])
        result=self.run_tool([VM,'--stack','2000000','-s','30000000','-d',str(image)])
        self.assertIn('r0 = 42\n',result.stdout)
        self.assertIn('r7 = 2000000\n',result.stdout)
        self.assertIn('status=halted',result.stdout)
        metadata=json.loads(mapping.read_text())
        self.assertFalse(any(name.startswith('fn___k3u_') for name in metadata['exports']))
        return assembly.read_text()
    def test_full_range_arithmetic_order_and_ternary_shifts(self):
        values=[0,1,2,3,9841,19682,MAX-1,MAX,MAX+1,MAX+2,R-2,R-1]
        pairs=[(a,b) for a in values for b in (0,1,3,MAX+1,R-1)]
        # Both sides of the bounded MUL cutoffs in each encoded quadrant.
        for a,b in [(3**13,3**13),(3**6,3**20),(3**20,3**6),(MAX,1)]:
            pairs += [((sa*(a+delta))%R,(sb*b)%R) for delta in (-1,0,1)
                      for sa in (-1,1) for sb in (-1,1)]
        pairs += [(MAX+1,MAX+1),(MAX+1,MAX+2),(R-1,MAX+1),(MAX,MAX),(R-1,1)]
        generator=random.Random(327)
        pairs += [(generator.randrange(R),generator.randrange(R)) for _ in range(48)]
        pairs += [(generator.randrange(R),generator.randrange(1,3**13)) for _ in range(24)]
        shifts=[index%27 for index in range(len(pairs))]
        data={'a':[a for a,b in pairs],'b':[b for a,b in pairs],
              'sum':[(a+b)%R for a,b in pairs],'difference':[(a-b)%R for a,b in pairs],
              'product':[(a*b)%R for a,b in pairs],
              'quotient':[a//b if b else 0 for a,b in pairs],
              'remainder':[a%b if b else 0 for a,b in pairs],
              'left':[(a*3**k)%R for (a,b),k in zip(pairs,shifts)],
              'right':[a//3**k for (a,b),k in zip(pairs,shifts)],
              'less':[int(a<b) for a,b in pairs]}
        source='\n'.join(f'unsigned int {name}[{len(pairs)}]={{{",".join(str(x)+"U" for x in numbers)}}};'
                         for name,numbers in data.items())
        source+=f'\nint shifts[{len(pairs)}]={{{",".join(map(str,shifts))}}};\n'
        source+=f'''int main(void){{int i=0;while(i<{len(pairs)}){{
 if(a[i]+b[i]!=sum[i])return 100+i;
 if(a[i]-b[i]!=difference[i])return 300+i;
 if(a[i]*b[i]!=product[i])return 500+i;
 if(a[i]/b[i]!=quotient[i])return 700+i;
 if(a[i]%b[i]!=remainder[i])return 900+i;
 if((a[i]<<shifts[i])!=left[i])return 1100+i;
 if((a[i]>>shifts[i])!=right[i])return 1300+i;
 if((a[i]<b[i])!=less[i])return 1500+i;
 if((a[i]>b[i])!=(b[i]<a[i]))return 1700+i;
 i++;
 }}return 42;}}
'''
        for base in (1000000,MAX+1000):
            with self.subTest(base=base):self.execute(source,base)
    def test_literals_promotions_calls_and_unsigned_wrap(self):
        source='''typedef unsigned long U;
typedef U (*Operation)(U,U);
U multiply(U a,U b){return a*b;}
int main(void){
 U all=7625597484986UL;unsigned high=3812798742494U;
 if(all+1U!=0U || -1U!=all)return -1;
 if(high<=3812798742493U || all<high)return -2;
 if(-1<1U || (long)-1<1U)return -3;
 Operation op=multiply;
 if(op(all,all)!=1U)return -4;
 if(all++!=7625597484986U || all!=0U)return -5;
 --all;all+=2U;all-=1U;
 if(all!=0U)return -6;
 unsigned char small=19682;
 if(small-1!=19681 || (char)7625597484986U!=-1)return -7;
 if(sizeof(unsigned)!=1 || sizeof(U)!=1)return -8;
 if(0x6ef79077fbaU!=7625597484986U)return -9;
 return 42;}
'''
        self.execute(source,MAX-1000)
    def test_runtime_is_private_and_emitted_only_when_needed(self):
        assembly=self.execute('unsigned main(void){return 42U;}')
        self.assertNotIn('fn___k3u_mul:',assembly)
        assembly=self.execute('unsigned multiply(unsigned a,unsigned b){return a*b;}int main(){return multiply(6U,7U);}')
        self.assertIn('fn___k3u_mul:',assembly)
    def test_private_helper_closure_for_single_operations(self):
        for expr,needed in [('a*b','add sub three mul'),
                            ('a/b','add sub compare three top divmod'),
                            ('a%b','add sub compare three top divmod'),
                            ('a<<b','three shl'),('a>>b','shr')]:
            with self.subTest(expr=expr):
                source='unsigned op(unsigned a,unsigned b){return '+expr+';}'
                source+='int main(void){return op(7U,2U)+'+str(42-{
                    'a*b':14,'a/b':3,'a%b':1,'a<<b':63,'a>>b':0}[expr])+';}'
                assembly=self.execute(source)
                actual={line.strip()[len('fn___k3u_'):-1] for line in assembly.splitlines()
                        if line.startswith('fn___k3u_') and line.endswith(':')}
                self.assertEqual(actual,set(needed.split()))

    def test_separately_linked_unsigned_units_keep_private_runtimes(self):
        sources={
          'main':'unsigned step(unsigned);unsigned half(unsigned);int main(void){return step(10U)+half(24U);}',
          'step':'unsigned step(unsigned value){return value*3U;}',
          'half':'unsigned half(unsigned value){return value/2U;}'}
        objects=[]
        for name,source in sources.items():
            unit=self.path/(name+'.c');unit.write_text(source)
            assembly=unit.with_suffix('.s');obj=unit.with_suffix('.k3o')
            command=[CC,'--stack','2000000','--link-symbols',str(unit),'-o',str(assembly)]
            if name!='main':command.append('--no-startup')
            self.run_tool(command);self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
            objects.append(obj)
        image=self.path/'combined.k3b';mapping=self.path/'combined.json'
        self.run_tool([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',ASM,'--base',str(MAX-100),
                       '--map',str(mapping),'-o',str(image),*map(str,objects)])
        result=self.run_tool([VM,'--stack','2000000','-s','1000000','-d',str(image)])
        self.assertIn('r0 = 42\n',result.stdout)
        self.assertIn('r7 = 2000000\n',result.stdout)
        self.assertFalse(any(name.startswith('fn___k3u_') for name in json.loads(mapping.read_text())['exports']))
    def test_invalid_width_literals_and_reserved_runtime_names(self):
        cases=[('unsigned long long n;int main(){return 0;}','multiword'),
               ('int main(){return 7625597484987U;}','27-trit range'),
               ('int main(){return 18446744073709551615ULL;}','literal suffix'),
               ('int __k3u_mul(int a,int b){return 0;}int main(){return 0;}','reserved')]
        for source,message in cases:
            with self.subTest(message=message):
                unit=self.path/'bad.c';output=self.path/'protected.s'
                unit.write_text(source);output.write_text('preserved')
                result=subprocess.run([CC,str(unit),'-o',str(output)],capture_output=True,text=True,timeout=30,check=False)
                self.assertNotEqual(result.returncode,0)
                self.assertIn(message,result.stderr)
                self.assertEqual(output.read_text(),'preserved')

if __name__=='__main__':unittest.main(verbosity=2)
