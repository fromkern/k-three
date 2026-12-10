#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Compile and execute the complete, unmodified pinned Linux lib/memcat_p.c.

The isolated component ABI supplies a real bounded native arena allocator.
This is not Kbuild, Linux's slab implementation, or a kernel boot test.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
SOURCE_SHA256='1e2235887a46cb0747ecbb4145a221b4ae51eb0652130fad7afe3bae5dc2cde1'
R=3**27
MAX=(R-1)//2
HEADER='''/* Isolated T27 component ABI, not a replacement Linux slab header. */
#define NULL 0
#define GFP_KERNEL 0
#define EXPORT_SYMBOL_GPL(symbol)
void *kmalloc_array(int count,int words,int flags);
'''
HARNESS='''void **__memcat_p(void **a,void **b);
int arena[64];int used;int capacity=64;
int first=10;int second=20;int third=30;
void *a[4];void *b[3];void *empty[1];
void *kmalloc_array(int count,int words,int flags){
 if(flags!=0 || count<=0 || words<=0)return 0;
 if(count>(capacity-used)/words)return 0;
 int *result=&arena[used];used+=count*words;return result;
}
int main(void){
 a[0]=&first;a[1]=&second;a[2]=&first;a[3]=0;
 b[0]=&third;b[1]=&second;b[2]=0;
 void **joined=__memcat_p(a,b);
 if(joined==0)return -1;
 if(joined[0]!=&first || joined[1]!=&second || joined[2]!=&first)return -2;
 if(joined[3]!=&third || joined[4]!=&second || joined[5]!=0)return -3;
 if(*(int *)joined[3]!=30)return -4;
 void **one=__memcat_p(empty,b);
 if(one==0 || one[0]!=&third || one[1]!=&second || one[2]!=0)return -5;
 void **two=__memcat_p(a,empty);
 if(two==0 || two[0]!=&first || two[2]!=&first || two[3]!=0)return -6;
 void **none=__memcat_p(empty,empty);
 if(none==0 || none[0]!=0)return -7;
 int before=used;capacity=used;
 if(__memcat_p(a,b)!=0 || used!=before)return -8;
 return 42;
}
'''

def run(command,output=None):
    result=subprocess.run(command,capture_output=True,text=True,timeout=60,check=False)
    if output is not None: output.write_text(result.stdout)
    if result.returncode:
        raise ValueError(f'command failed ({result.returncode}): {command}\n{result.stdout}\n{result.stderr}')
    return result

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream',required=True,type=Path)
    parser.add_argument('--output',type=Path,default=ROOT/'build/upstream-memcat')
    args=parser.parse_args()
    try:
        source=args.upstream/'lib/memcat_p.c'
        data=source.read_bytes()
        if hashlib.sha256(data).hexdigest()!=SOURCE_SHA256:
            raise ValueError('memcat_p.c differs from the pinned upstream source; refusing an altered fixture')
        cc=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
        asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
        vm=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
        args.output.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='k3-upstream-memcat-') as directory:
            scratch=Path(directory);include=scratch/'include/linux';include.mkdir(parents=True)
            (include/'slab.h').write_text(HEADER)
            unit=scratch/'memcat.c'
            run([os.environ.get('K3CPP','cc'),'-E','-P','-undef','-nostdinc',
                 '-I'+str(scratch/'include'),str(source)],unit)
            harness=scratch/'harness.c';harness.write_text(HARNESS)
            objects=[]
            for name,cfile in [('memcat',unit),('harness',harness)]:
                assembly=args.output/(name+'.s');obj=args.output/(name+'.k3o')
                command=[cc,'--link-symbols','--stack','2000000',str(cfile),'-o',str(assembly)]
                if name=='memcat':command.append('--no-startup')
                run(command);run([asm,'-r',str(assembly),'-o',str(obj)]);objects.append(obj)
            harness_metadata=json.loads(objects[1].read_text())
            offset=next(s['offset'] for s in harness_metadata['symbols'] if s['name']=='g_arena')
            upstream_words=len(json.loads(objects[0].read_text())['words'])
            # A second placement puts the actual allocation across the T27 cut.
            bases=[2**32+3,MAX-1-upstream_words-offset]
            results=[]
            for index,base in enumerate(bases):
                image=args.output/f'memcat-{index}.k3b';mapping=args.output/f'memcat-{index}.json'
                run([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',asm,'--base',str(base),
                     '--map',str(mapping),'-o',str(image),*map(str,objects)])
                result=run([vm,'--stack','2000000','-d',str(image)])
                if not all(x in result.stdout for x in ('r0 = 42\n','r7 = 2000000\n','status=halted')):
                    raise ValueError('native upstream component result mismatch: '+result.stdout)
                (args.output/f'memcat-{index}.log').write_text(result.stdout)
                results.append({'base':base,'exit':result.returncode,'output':result.stdout})
        report={'upstream_version':json.loads((ROOT/'linux/upstream.json').read_text())['version'],
                'source':'lib/memcat_p.c','source_sha256':SOURCE_SHA256,
                'whole_source_unmodified':True,'abi':'t27-word-v1',
                'header_scope':'isolated component ABI, bounded native arena allocator',
                'upstream_headers_compiled':False,'is_kernel_build':False,'is_linux_boot':False,
                'cases':['two nonempty arrays and duplicates','first empty','second empty',
                         'both empty','allocation exhaustion preserves arena state'],
                'executions':results}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print('upstream memcat_p.c: 5 cases at 2 native placements, including the T27 pointer cut; passed')
        print('Complete source unchanged; isolated component ABI. No upstream kernel build or boot asserted.')
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        print('test_upstream_memcat: '+str(error),file=sys.stderr);return 1

if __name__=='__main__':sys.exit(main())
