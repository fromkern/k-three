#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native inline immediate assembly, layout constants and fail-closed limits."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativeAssembly(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory(prefix='k3-asm-c-');self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def compile(self,text,good=True):
        source=self.path/'unit.c';assembly=self.path/'unit.s';source.write_text(text);assembly.write_text('preserved')
        result=subprocess.run([CC,'--stack','2000000','-fverbose-asm',str(source),'-o',str(assembly)],capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode==0,good,result.stderr)
        if not good:self.assertEqual(assembly.read_text(),'preserved');self.assertIn('error:',result.stderr)
        return assembly
    def test_native_instructions_constant_substitutions_and_basic_global_asm(self):
        assembly=self.compile('''asm(".equ VALUE, 42");
int result;
int main(void){asm volatile("li r0, %c0\\naddi r0, %n1\\nli r1, g_result\\nstore r0, [r1]" : : "i" (40+4), "n" (2));return result;}
''')
        text=assembly.read_text();self.assertIn('li r0, 44\naddi r0, -2',text)
        self.assertIn('; native T27 main:',text)
        image=self.path/'image.k3b'
        subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,capture_output=True)
        result=subprocess.run([VM,'--stack','2000000','-d',str(image)],capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,0,result.stdout);self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
    def test_nested_layout_expressions_and_marker_templates(self):
        assembly=self.compile('''struct Inner{int x;int row[3];};typedef struct Outer{int head;struct Inner part[2];int tail;} Outer;
int main(void){asm volatile("\\n.ascii \\"->SIZE %0 sizeof(Outer)\\"" : : "i" (sizeof(Outer)));
 asm volatile("\\n.ascii \\"->FIELD %c0 offsetof\\"" : : "i" (__builtin_offsetof(Outer,part[1].row[2])));
 asm volatile("\\n.ascii \\"->\\"" : : );return 0;}
''')
        text=assembly.read_text();self.assertIn('->SIZE 10 sizeof(Outer)',text);self.assertIn('->FIELD 8 offsetof',text)
    def test_asm_inside_statement_expression_preserves_outer_ast(self):
        assembly=self.compile('''int main(void){int n=2;return 40+({asm volatile("; immediate %0" : : "i" (sizeof(int)));n;});}''')
        image=self.path/'nested.k3b';subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,capture_output=True)
        result=subprocess.run([VM,'--stack','2000000','-d',str(image)],capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,0,result.stdout);self.assertIn('r0 = 42\n',result.stdout)
    def test_large_offset_template_pool_and_capacity_rejection(self):
        # Real offset generators exceed the former 256-literal lexer limit.
        body=''.join('asm("; offset %0" : : "i" ('+str(i)+'));' for i in range(300))
        assembly=self.compile('int main(void){'+body+'return 0;}')
        text=assembly.read_text()
        for i in range(300):self.assertIn('; offset '+str(i)+'\n',text)
        too_many='asm("; unused");'*2049
        self.compile('int main(void){'+too_many+'return 0;}',False)
    def test_unsupported_operands_and_invalid_offsets_preserve_output(self):
        cases=['asm("nop" : "=r"(n));','asm("nop" : : "r"(42));','asm("nop" : : "i"(n));',
               'asm("nop" : : : "memory");','asm("%1" : : "i"(42));','asm("%z0" : : "i"(42));',
               'asm(L"nop");','asm("nop\\0");',
               'asm("%0" : : "i"(__builtin_offsetof(struct S,values[2])));']
        for statement in cases:
            with self.subTest(statement=statement):self.compile('struct S{int values[2];};int main(void){int n=42;'+statement+'return n;}',False)
if __name__=='__main__':unittest.main(verbosity=2)
