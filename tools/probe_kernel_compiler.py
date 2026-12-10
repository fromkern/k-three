#!/usr/bin/env python3
"""Inventory frontend capabilities; this does not compile or boot Linux."""
from pathlib import Path
import argparse
import json
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
PROBES=[
 ('native_word_size','int main(){return sizeof(int);}',1,'include/linux/types.h'),
 ('native_word_range','int main(){return 3812798742493;}',3812798742493,'include/linux/types.h'),
 ('native_trit_shift','int main(){return 1<<6;}',729,'include/linux/pfn.h'),
 ('index_positive_cut','int main(){int *p=(int *)3812798742493;return (int)&p[1];}',-3812798742493,'mm/memory.c'),
 ('index_negative_cut','int main(){int *p=(int *)-3812798742493;return (int)&p[-1];}',3812798742493,'mm/page_alloc.c'),
 ('unsigned_int','unsigned int main(){return 42;}',42,'include/linux/types.h'),
 ('unsigned_long','unsigned long main(){return 42;}',42,'lib/math/int_sqrt.c'),
 ('native_unsigned_wrap','int main(){unsigned value=7625597484986U;return value+1U;}',0,'include/linux/types.h'),
 ('native_unsigned_division','int main(){unsigned value=7625597484986U;return value/3U;}',2541865828328,'lib/math/lcm.c'),
 ('char_objects','int main(){char value=42;return value;}',42,'lib/argv_split.c'),
 ('const_objects','int main(){const int value=42;return value;}',42,'lib/argv_split.c'),
 ('enum_objects','enum E{VALUE=42};int main(){return VALUE;}',42,'include/linux/irq.h'),
 ('static_function','static int value(){return 42;} int main(){return value();}',42,'lib/argv_split.c'),
 ('static_global','static int value=42;int main(){return value;}',42,'init/main.c'),
 ('volatile_object','int main(){volatile int value=42;return value;}',42,'include/linux/compiler_types.h'),
 ('void_function','void value(){} int main(){value();return 42;}',42,'lib/argv_split.c'),
 ('pointer_to_pointer','int main(){int value=42;int *p=&value;int **q=&p;return **q;}',42,'lib/argv_split.c'),
 ('pointer_member','struct S{int value;};int main(){struct S s;struct S *p=&s;p->value=42;return p->value;}',42,'init/main.c'),
 ('function_pointer','typedef int (*F)(int);int add(int n){return n+1;}int main(){F f=add;return f(41);}',42,'include/linux/bsearch.h'),
 ('native_character_wrap','int main(){unsigned char c=-1;return c;}',19682,'lib/argv_split.c'),
 ('native_boolean','int main(){_Bool value=-42;return value;}',1,'include/linux/types.h'),
 ('cast_expression','int main(){return (int)42;}',42,'include/linux/pfn.h'),
 ('typeof_expression','int main(){int a=42;typeof(a) b=a;return b;}',42,'include/linux/container_of.h'),
 ('statement_expression','int main(){return ({int a=42;a;});}',42,'include/linux/container_of.h'),
 ('omitted_conditional','int main(){int n=41;int value=n++ ?:99;return value+(n==42);}',42,'lib/math/lcm.c'),
 ('native_constant_shift','enum{PAGE=1<<6};int main(){return PAGE;}',729,'include/linux/pfn.h'),
 ('designated_initializer','int values[2]={[1]=42};int main(){return values[1];}',42,'lib/errname.c'),
 ('static_member_address','struct S{int a;int b;};struct S value;int *p=&value.b;int main(){*p=42;return value.b;}',42,'include/linux/list.h'),
 ('pointer_to_array','int rows[2][3];int (*p)[3]=&rows[1];int main(){p[0][2]=42;return rows[1][2];}',42,'include/linux/types.h'),
 ('nested_designated_initializer','struct S{int row[3];};struct S values[2]={[1].row[2]=42};int main(){return values[1].row[2];}',42,'lib/errname.c'),
 ('native_union_layout','union U{int a;int b[3];};int main(){union U value;value.a=42;if(sizeof(value)!=3)return -1;return value.b[0];}',42,'include/linux/compiler_types.h'),
 ('statement_expression_return','int f(){return 100+({return 42;0;});}int main(){return f();}',42,'include/linux/container_of.h'),
 ('native_wide_literal',r"int main(){return L'\U0001f600';}",128512,'include/linux/efi.h'),
 ('native_wide_extent','int main(){int *text=L"wide";return text[0]-77;}',42,'include/linux/efi.h'),
 ('aggregate_layout','struct S{int a;int b[2];};int main(){return sizeof(struct S);}',3,'include/linux/types.h'),
]

def run(command):
    return subprocess.run(command,capture_output=True,text=True,check=False,timeout=20)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler',default=str(ROOT/'build/k3cc'))
    parser.add_argument('--assembler',default=str(ROOT/'build/k3asm'))
    parser.add_argument('--vm',default=str(ROOT/'build/k3vm'))
    parser.add_argument('--upstream',type=Path)
    parser.add_argument('-o','--output',required=True,type=Path)
    args=parser.parse_args()
    results=[]
    with tempfile.TemporaryDirectory(prefix='k3-kernel-compiler-') as directory:
        scratch=Path(directory)
        for name,source,expected,reference in PROBES:
            cfile=scratch/(name+'.c'); assembly=scratch/(name+'.s'); image=scratch/(name+'.k3b')
            cfile.write_text(source+'\n')
            result=run([args.compiler,str(cfile),'-o',str(assembly)])
            record={'feature':name,'upstream_reference':reference,'source':source,
                    'expected_native_result':expected,'compile_exit':result.returncode,
                    'diagnostic':result.stderr[-2000:]}
            if args.upstream:
                path=args.upstream/reference
                if not path.is_file(): raise ValueError('upstream reference missing: '+str(path))
                record['reference_verified_present']=True
            if result.returncode:
                record['status']='frontend_rejected'
            else:
                assembled=run([args.assembler,str(assembly),'-o',str(image)])
                if assembled.returncode:
                    record['status']='assembly_failed';record['diagnostic']=assembled.stderr[-2000:]
                else:
                    executed=run([args.vm,'-d','-s','1000000',str(image)])
                    record['status']='native_result_verified' if executed.returncode==0 and (
                        f'r0 = {expected}\n' in executed.stdout) else 'wrong_result_or_trap'
                    record['execution_exit']=executed.returncode
                    record['execution_output']=executed.stdout[-1000:]
            results.append(record)
    report={'kind':'K3 compiler capability inventory','abi':'t27-word-v1',
            'is_upstream_kernel_build':False,'is_linux_boot':False,
            'ready_for_upstream':False,'probes':results}
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    for result in results: print(result['feature']+': '+result['status'])
    print('No upstream kernel compilation or boot is asserted.')

if __name__=='__main__': main()
