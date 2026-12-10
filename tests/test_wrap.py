#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native modulo-3^27 signed/pointer flag semantics and real relocations."""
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
R=3**27;MAX=(R-1)//2

def balanced(value):return (value+MAX)%R-MAX
class NativeWrapping(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory(prefix='k3-wrapping-');self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def run_tool(self,args,good=True):
        result=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=120,check=False)
        self.assertEqual(result.returncode==0,good,(args,result.stdout,result.stderr));return result
    def compile(self,text,flags):
        source=self.path/'unit.c';assembly=self.path/'unit.s';obj=self.path/'unit.k3o';source.write_text(text)
        self.run_tool([CC,'--stack','2000000','--link-symbols',*flags,source,'-o',assembly])
        self.run_tool([ASM,'-r',assembly,'-o',obj]);return obj
    def execute(self,text,flags=('-fno-strict-overflow',)):
        obj=self.compile(text,flags)
        for base in [1000000,MAX+1000]:
            image=self.path/'image.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',str(base),obj,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-s','50000000','-d',image])
            self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
    def test_full_signed_range_against_independent_integer_oracle(self):
        generator=random.Random(27327)
        pairs=[(MAX,1),(-MAX,-1),(MAX,MAX),(-MAX,-MAX),(-MAX,MAX),(0,MAX)]
        pairs += [(generator.randint(-MAX,MAX),generator.randint(-MAX,MAX)) for _ in range(42)]
        text=''
        for name,values in [('a',[a for a,b in pairs]),('b',[b for a,b in pairs]),
                            ('sum',[balanced(a+b) for a,b in pairs]),('diff',[balanced(a-b) for a,b in pairs]),
                            ('product',[balanced(a*b) for a,b in pairs])]:
            text+=f'int {name}[{len(pairs)}]={{'+','.join(map(str,values))+'};\n'
        text+=f'''int main(void){{int i=0;while(i<{len(pairs)}){{
 if(a[i]+b[i]!=sum[i] || a[i]-b[i]!=diff[i] || a[i]*b[i]!=product[i])return -1;i++;}}return 42;}}'''
        self.execute(text,('-fwrapv',))
    def test_constant_folding_compounds_increments_and_native_shifts(self):
        self.execute(f'''int folded={MAX}+1;int product={MAX}*{MAX};
int main(void){{int n={MAX};if(n++!={MAX} || n!={-MAX})return -1;
 if(--n!={MAX})return -2;n+=1;if(n!={-MAX})return -3;
 n-=1;if(n!={MAX})return -4;n*=n;
 if(n!=product || folded!={-MAX})return -5;
 if((-5>>1)!=-2 || -({-MAX})!={MAX})return -6;return 42;}}''')
    def test_pointer_numeric_wrap_and_large_native_stride(self):
        expected=balanced(MAX*3)
        self.execute(f'''struct Row{{int x[3];}};
int *zero=(int *)-1+1;int *last=(int *)0-1;
struct Row *row=(struct Row *)0+{MAX};
int main(void){{if(zero!=0 || (int)last!=-1 || (int)row!={expected})return -1;
 struct Row *runtime=(struct Row *)0;int n={MAX};runtime+=n;
 if((int)runtime!={expected})return -2;return 42;}}''')
    def test_static_symbol_wrapping_in_k3o_elf_and_absolute_assembly(self):
        text='extern int edge;int *p=&edge-1;int main(void){if((int)p!=-1)return -1;return 42;}'
        obj=self.compile(text,['-fno-strict-overflow'])
        data=json.loads(obj.read_text());self.assertTrue(any(r['type']=='WRAP27' and r['addend']==-1 for r in data['relocations']))
        assembly=self.path/'edge.s';edge=self.path/'edge.k3o';assembly.write_text('.global g_edge\ng_edge:.word 0\n')
        self.run_tool([ASM,'-r',assembly,'-o',edge]);elf=self.path/'unit.elf.o'
        self.run_tool([sys.executable,ROOT/'tools/k3elf.py',obj,'-o',elf])
        for candidate in [obj,elf]:
            image=self.path/'wrapped.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,edge,candidate,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-d',image]);self.assertIn('r0 = 42\n',result.stdout)
        # Signed wrapping alone does not authorize a wrapping symbol relocation.
        strict=self.compile(text,['-fwrapv'])
        image=self.path/'preserved.k3b';image.write_bytes(b'preserved')
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,edge,strict,'-o',image],False)
        self.assertEqual(image.read_bytes(),b'preserved')
        assembly.write_text('edge:.word wrap(edge-1)\n');absolute=self.path/'absolute.k3'
        self.run_tool([ASM,assembly,'-o',absolute]);self.assertEqual(absolute.read_text().strip(),'-1')
    def test_option_order_and_default_overflow_still_trap(self):
        text=f'int main(void){{int n={MAX};return n+1;}}'
        for flags in [[],['-fwrapv','-fno-wrapv'],['-fno-strict-overflow','-fstrict-overflow']]:
            obj=self.compile(text,flags);image=self.path/'trap.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base','1000000',obj,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-d',image],False)
            self.assertEqual(result.returncode,2);self.assertIn('reason=overflow',result.stdout)
        self.execute(f'int main(void){{int n={MAX};if(n+1!={-MAX})return -1;return 42;}}',['-fstrict-overflow','-fwrapv'])
    def test_driver_forwards_real_wrap_flags(self):
        source=self.path/'driver.c';obj=self.path/'driver.o';source.write_text(f'int folded={MAX}+1;int get(void){{return folded;}}')
        self.run_tool([sys.executable,ROOT/'tools/k3-linux-cc','-c','-fno-strict-overflow','--k3-object-format=elf',source,'-o',obj])
        self.assertTrue(obj.read_bytes().startswith(b'\x7fELF'))
if __name__=='__main__':unittest.main(verbosity=2)
