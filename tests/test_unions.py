#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Validate native union layout, anonymous promotion and typed alias access."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
MAX=(3**27-1)//2
class NativeUnions(unittest.TestCase):
    def run_source(self,text,success=True):
        with tempfile.TemporaryDirectory(prefix='k3-unions-') as directory:
            path=Path(directory);source=path/'unit.c';assembly=path/'unit.s';image=path/'unit.k3b'
            source.write_text(text);assembly.write_text('preserved')
            result=subprocess.run([CC,'--stack','2000000',str(source),'-o',str(assembly)],capture_output=True,text=True,timeout=30)
            self.assertEqual(result.returncode==0,success,result.stderr)
            if not success:
                self.assertIn('error:',result.stderr);self.assertEqual(assembly.read_text(),'preserved');return
            for base in (1000000,MAX+1000):
                subprocess.run([ASM,'--base',str(base),str(assembly),'-o',str(image)],check=True,capture_output=True,timeout=30)
                result=subprocess.run([VM,'--stack','2000000','-d',str(image)],capture_output=True,text=True,timeout=30)
                self.assertEqual(result.returncode,0,(result.stdout,result.stderr))
                self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
    def test_nested_first_choice_advances_past_union(self):
        prefix="""struct step {union {int (*single)(int); int pad[3];} startup; int next;};
int inc(int value){return value+1;}
"""
        self.run_source(prefix+"""
static struct step table[]={[0]={.startup.single=inc,41},[2]={.startup.single=0,.next=7}};
int main(void){
 if(sizeof(table)!=12 || table[1].startup.single || table[2].startup.single || table[2].next!=7)return -1;
 return table[0].startup.single(table[0].next);
}""")
        self.run_source(prefix+'struct step bad={.startup.pad[1]=1};int main(void){return 0;}',False)

    def test_designators_surrounding_anonymous_union(self):
        self.run_source("""struct Request{int tag;union{int one;int two[2];};int flags;};
struct Request initial={.tag=10,.flags=11};
int main(void){
    struct Request item;
    item.two[1]=42;
    item=(struct Request){.tag=initial.tag,.flags=initial.flags};
    if(item.one || item.two[1] || initial.two[1])return -1;
    return item.tag+item.flags+initial.tag+initial.flags;
}""")
    def test_maximum_extent_zero_offsets_and_native_value_views(self):
        self.run_source('''union U{int word;unsigned long natural;char narrow;int array[3];};
union U global;int *p=&global.array[0];
int main(void){union U local;local.array[2]=42;local.word=40;
 if(sizeof(union U)!=3 || __builtin_offsetof(union U,array)!=0)return -1;
 if(local.array[0]!=40 || local.array[2]!=42)return -2;
 local.natural=7625597484986UL;if(local.word!=-1 || local.narrow!=-1)return -3;
 *p=42;return global.word;}
''')
    def test_anonymous_aggregates_promote_aliases_and_preserve_offsets(self):
        self.run_source('''struct Trace{int head;union{struct{int correct;int incorrect;};
 struct{int miss;int hit;};int counts[2];};int tail;};
int main(void){struct Trace trace;trace.head=9;trace.correct=20;trace.incorrect=22;trace.tail=42;
 if(sizeof(trace)!=4 || __builtin_offsetof(struct Trace,tail)!=3)return -1;
 if(trace.miss!=20 || trace.hit!=22 || trace.counts[1]!=22)return -2;
 if(&trace.correct!=&trace.counts[0] || trace.head!=9)return -3;
 return trace.miss+trace.hit;}
''')
    def test_nested_anonymous_struct_and_qualified_access(self):
        self.run_source('''struct S{int head;struct{int left;int right[2];};int tail;};
int main(void){struct S value={.head=1,.left=20,.right={22,3},.tail=4};
 const struct S *p=&value;
 if(sizeof(value)!=5 || p->right[1]!=3)return -1;
 return p->left+p->right[0];}
''')
    def test_first_anonymous_struct_preserves_designators_and_skips_aliases(self):
        prefix="""struct map { union { struct {int ids[2]; int count;};
                   struct {int *forward;int *reverse;};};int tail;};"""
        self.run_source(prefix+"""
static struct map a={.ids[1]=20,.count=10,12};
int main(void){
 struct map b={.count=7,.ids[0]=9,.tail=3};
 if(a.ids[0] || b.count!=7 || b.ids[0]!=9 || b.tail!=3)return -1;
 return a.ids[1]+a.count+a.tail;
}""")
        self.run_source(prefix+'struct map b={.reverse=0};int main(void){return 0;}',False)
    def test_first_promoted_member_static_initializer(self):
        self.run_source('struct S{union{int a;int b;};};struct S value={.a=42};'
                        'int main(void){return value.a==42 ? value.b : 0;}')
    def test_invalid_tags_promotions_and_unimplemented_initializers_reject(self):
        for source in [
          'struct S{int a;};union S{int b;};',
          'union S{int a;};struct S{int b;};',
          'struct S{int a;struct{int a;};};',
          'union U{int a;};union U value={.a=42};',
          'struct S{union{int a;int b;};};struct S value={.missing=42};',
          'struct Inner{int a;};struct Outer{struct Inner;};',
          'struct S{int a;};int f(){const struct S s; s.a=1;return 0;}',
        ]:
            with self.subTest(source=source):self.run_source(source+'int main(void){return 42;}',False)
if __name__=='__main__':unittest.main(verbosity=2)
