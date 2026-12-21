#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Execute typed native aggregate initialization, including real relocations."""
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
MAX=(3**27-1)//2

class ObjectInitializers(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='k3-initializers-')
        self.path=Path(self.temporary.name)
    def tearDown(self):self.temporary.cleanup()
    def run_tool(self,command,success=True):
        result=subprocess.run(command,capture_output=True,text=True,timeout=60,check=False)
        self.assertEqual(result.returncode==0,success,(command,result.stdout,result.stderr))
        return result
    def execute(self,source,cut_symbol=None,stack=2000000):
        unit=self.path/'unit.c';assembly=self.path/'unit.s';obj=self.path/'unit.k3o'
        unit.write_text(source)
        self.run_tool([CC,'--link-symbols','--stack',str(stack),str(unit),'-o',str(assembly)])
        self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
        metadata=json.loads(obj.read_text())
        offset=next(x['offset'] for x in metadata['symbols'] if x['name']==cut_symbol) if cut_symbol else 0
        for base in (1000000,MAX-1-offset):
            image=self.path/'image.k3b'
            self.run_tool([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',ASM,
                           '--base',str(base),str(obj),'-o',str(image)])
            result=self.run_tool([VM,'--stack',str(stack),'-s','10000000','-d',str(image)])
            self.assertIn('r0 = 42\n',result.stdout)
            self.assertIn(f'r7 = {stack}\n',result.stdout)
            self.assertIn('status=halted',result.stdout)
    def test_tentative_definitions_share_initialized_storage(self):
        self.execute("""
struct ops { int (*call)(int); };
static const struct ops table;
static const struct ops *saved = &table;
static int add(int n) { return n+2; }
static const struct ops table = { .call=add };
static const struct ops table;
int value; int value; int value=40; int value;
int main(void) { return saved==&table ? saved->call(value) : -1; }
""", "g_table")
    def test_large_local_clear_reinitializes_reused_frame(self):
        # Exercise a frame spanning two identity-mapped pages as well as
        # the normal single-page test stack.
        for size,stack in ((243,2000000),(729,5832)):
            self.execute("""
struct block { int first; int cells[N]; int last; };
int run(int seed) {
    struct block b={.first=20,.cells={[N-1]=2},.last=20};
    if(seed) { b.cells[0]=11; b.cells[N/2]=14; return 0; }
    if(b.cells[0] || b.cells[N/2] || b.cells[N-2])return -1;
    return b.first+b.cells[N-1]+b.last;
}
int main(void){run(1);return run(0);}
""".replace("N",str(size)),stack=stack)
        code=(self.path/'unit.s').read_text()
        self.assertLess(code.count('store r0, [r1]'),40)

    def test_constant_subobject_frame_displacements(self):
        self.execute("""
struct frame {int a[42]; int tail;};
int main(void) {
    int guard=31;
    struct frame f={.a={[0]=1,[2]=2,[41]=3},.tail=5};
    int end=17;
    if(f.a[1] || f.a[40] || end!=17 || guard!=31)return -1;
    return guard+f.a[0]+f.a[2]+f.a[41]+f.tail;
}""")
        asm=(self.path/'unit.s').read_text()
        self.assertIn('li r1, #-44',asm)
        self.assertIn('ldi r1, #-2',asm)

    def test_nested_record_expression_and_empty_lock(self):
        self.execute('''struct Empty {};
struct Lock { struct Empty raw; };
struct Pair { int x,y; };
struct Item { int id; struct Lock lock; struct Pair p; int tail; };
int main(void) {
    int i=20;
    struct Pair pair={21,22};
    struct Item one={.id=7,.lock=(struct Lock){.raw={}},.p=pair,9};
    struct Item two={8,(struct Lock){},(struct Pair){i++,22},10};
    struct Pair flat[2]={1,2,3,4};
    if(one.p.x!=21 || one.p.y!=22 || one.tail!=9 || one.id!=7)return -1;
    if(i!=21 || two.id!=8 || two.tail!=10 || flat[1].y!=4)return -2;
    return two.p.x+two.p.y;
}''')
    def test_nested_struct_arrays_designator_continuation_and_overrides(self):
        self.execute('''struct Inner{int a[3];int b;};
struct Outer{int prefix;struct Inner part[2];int tail;};
struct Outer data={.part[0].a[1]=20,22,30,.part[1]={.b=42},.tail=9};
int main(void){struct Outer local={.tail=4,.part[1].a={1,2,3},.prefix=7};
 if(data.prefix || data.part[0].a[0] || data.part[0].a[1]!=20)return -1;
 if(data.part[0].a[2]!=22 || data.part[0].b!=30 || data.part[1].a[2])return -2;
 if(data.part[1].b!=42 || data.tail!=9)return -3;
 if(local.part[0].b || local.part[1].b || local.prefix!=7 || local.tail!=4)return -4;
 if(local.part[1].a[2]!=3)return -5;
 struct Inner overwritten={.a={9,8,7},.a={[1]=42}};
 if(overwritten.a[0] || overwritten.a[1]!=42 || overwritten.a[2])return -6;
 return 42;}
''','g_data')
    def test_brace_elision_and_nested_designator_following_subobjects(self):
        self.execute('''int matrix[3][3]={{1},[1][1]=20,22,30};
struct S{int row[3];int tail;};struct S global={1,2,3,42};
int main(void){int local[2][3]={1,2,3,4,5,42};
 struct S s={.row[1]=20,22,42};
 if(matrix[0][0]!=1 || matrix[0][1] || matrix[1][0])return -1;
 if(matrix[1][1]!=20 || matrix[1][2]!=22 || matrix[2][0]!=30 || matrix[2][1])return -2;
 if(s.row[0] || s.row[1]!=20 || s.row[2]!=22 || s.tail!=42)return -3;
 if(global.row[2]!=3 || global.tail!=42 || local[1][0]!=4)return -4;
 return local[1][2];}
''','g_matrix')
    def test_local_runtime_expressions_once_and_native_conversions(self):
        self.execute('''int calls;int next(void){calls++;return calls;}
struct S{char narrow;unsigned char natural;_Bool flag;int *pointer;int values[3];};
int main(void){int value=42;
 struct S local={.values={next(),next(),next()},.narrow=9842,.natural=-1,.flag=-9,.pointer=&value};
 int *pointers[2]={&value,local.pointer};
 if(calls!=3 || local.values[0]!=1 || local.values[1]!=2 || local.values[2]!=3)return -1;
 if(local.narrow!=-9841 || local.natural!=19682 || local.flag!=1)return -2;
 if(pointers[0]!=pointers[1] || *local.pointer!=42)return -3;
 return *pointers[1];}
''')
    def test_static_callback_pointer_fields_and_single_word_structs(self):
        self.execute('''struct One{int value;};struct One one={.value=42};
int add(int n){return n+1;}int values[3]={20,21,42};
struct Record{int *p;int (*function)(int);const char *text;};
struct Record records[2]={[1]={.function=add,.p=&values[1],.text="n42"+1}};
int *scalar={&values[2]};int nested={{{42}}};
int main(void){
 if(one.value!=42 || nested!=42 || *scalar!=42)return -1;
 if(records[0].p || records[0].function || records[0].text)return -2;
 if(records[1].text[0]!=52 || records[1].text[1]!=50)return -3;
 return records[1].function(*records[1].p)+20;}
''','g_records')
    def test_native_character_array_strings_and_partial_zero_fill(self):
        self.execute('''char text[5]="ab" "c";char exact[2]="42";
unsigned char natural[3]={'\\x2672',0,0};
struct S{char name[4];int value;};struct S named={.name={"x"},.value=42};
int main(void){char local[4]="42";char empty[3]={};
 if(text[0]!=97 || text[2]!=99 || text[3] || text[4])return -1;
 if(exact[0]!=52 || exact[1]!=50 || local[2] || local[3])return -2;
 if(natural[0]!=9842 || named.name[0]!=120 || named.name[1])return -3;
 if(empty[0] || empty[1] || empty[2])return -4;
 return named.value;}
''','g_text')
    def test_sparse_array_designators_against_independent_integer_oracle(self):
        generator=random.Random(729)
        expected=[0]*81;entries=[]
        for _ in range(54):
            index=generator.randrange(len(expected));value=generator.randrange(-500,501)
            expected[index]=value;entries.append(f'[{index}]={value}')
        source='int values[81]={'+','.join(entries)+'};\n'
        source+='int expected[81]={'+','.join(map(str,expected))+'};\n'
        source+='int main(void){int i=0;while(i<81){if(values[i]!=expected[i])return i+100;i++;}return 42;}'
        self.execute(source,'g_values')
    def test_invalid_initializers_reject_and_preserve_output(self):
        cases=[
          'int n=0; int n=1;', 'static int a[2]; static int a[3];',
          'int n; static int n;', 'int x=0; int x; int x=0;',
          'int a[2]={[2]=42};','int a[2]={[-1]=42};','int a[2]={[1UL<<26]=42};',
          'int a[2]={1,2,3};','int a[2]={.value=42};','int scalar={[0]=42};',
          'struct S{int a;};struct S s={.missing=42};',
          'struct S{int a;};struct S s={[0]=42};',
          'struct S{int a;};struct S s={.a[0]=42};',
          'int a[2]={[0] 42};','int scalar={1,2};',
          'int n;int a[2]={[n]=42};','int n;int a[2]={n};',
          'char a[2]="too long";','char a[2]={"x",42};',
          'int f(int n);struct S{int (*f)(int);};struct S s={.f="text"};',
          'struct S{const int *p;};const int a=42;struct S s={.p=&a};int *bad=s.p;',
        ]
        for source in cases:
            with self.subTest(source=source):
                unit=self.path/'bad.c';output=self.path/'preserved.s'
                unit.write_text(source+'int main(void){return 0;}');output.write_text('preserved')
                result=self.run_tool([CC,str(unit),'-o',str(output)],False)
                self.assertIn('error:',result.stderr)
                self.assertEqual(output.read_text(),'preserved')

if __name__=='__main__':unittest.main(verbosity=2)
