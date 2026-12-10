#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Execute unchanged Linux lcm.c with a real native Euclidean GCD component.

This isolated scalar ABI does not implement upstream headers, Kbuild or boot.
"""
from pathlib import Path
import argparse
import hashlib
import json
import math
import os
import random
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
SOURCE_SHA256='28e70a2845b53d2c693da9154b23cf7db3fde34de4d6fb743e45c1746aed178c'
GCD_SHA256='5e2ccd0128e6bf31d76c9c7c3bcba61392aa22688a22badf8b5cd2d8dcea8f79'
R=3**27
MAX=(R-1)//2
HEADERS={
    'compiler.h':'/* No compiler annotations are used by this component. */\n',
    'kernel.h':'/* The native branch needs no host kernel helpers. */\n',
    'gcd.h':'unsigned long gcd(unsigned long a,unsigned long b);\n',
    'export.h':'#define EXPORT_SYMBOL_GPL(symbol)\n',
    'lcm.h':'unsigned long lcm(unsigned long a,unsigned long b);\n'
            'unsigned long lcm_not_zero(unsigned long a,unsigned long b);\n',
}

def run(command,output=None,cwd=None):
    result=subprocess.run(command,cwd=cwd,capture_output=True,text=True,timeout=120,check=False)
    if result.returncode:
        raise ValueError(f'command failed ({result.returncode}): {command}\n{result.stdout}\n{result.stderr}')
    if output is not None:output.write_text(result.stdout)
    return result

def harness(pairs):
    results=[math.lcm(a,b)%R for a,b in pairs]
    data={'a':[a for a,b in pairs],'b':[b for a,b in pairs],
          'expected_gcd':[math.gcd(a,b) for a,b in pairs],
          'expected_lcm':results,
          'expected_nonzero':[value if value else b if b else a for (a,b),value in zip(pairs,results)]}
    text='''#include <k3/math.h>
unsigned long lcm(unsigned long a,unsigned long b);
unsigned long lcm_not_zero(unsigned long a,unsigned long b);
unsigned long gcd(unsigned long a,unsigned long b);
'''
    text+='\n'.join(f'unsigned long {name}[{len(pairs)}]={{{",".join(str(x)+"UL" for x in values)}}};'
                    for name,values in data.items())
    text+=f'''\nint main(void){{int i=0;while(i<{len(pairs)}){{
 if(k3t_gcd(a[i],b[i])!=expected_gcd[i])return 100+i;
 if(gcd(a[i],b[i])!=expected_gcd[i])return 400+i;
 if(lcm(a[i],b[i])!=expected_lcm[i])return 200+i;
 if(lcm_not_zero(a[i],b[i])!=expected_nonzero[i])return 300+i;
 i++;
 }}return 42;}}
'''
    return text

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream',required=True,type=Path)
    parser.add_argument('--output',type=Path,default=ROOT/'build/upstream-lcm')
    args=parser.parse_args()
    try:
        source=args.upstream/'lib/math/lcm.c'
        if hashlib.sha256(source.read_bytes()).hexdigest()!=SOURCE_SHA256:
            raise ValueError('lcm.c differs from the pinned upstream source; refusing an altered fixture')
        gcd_source=args.upstream/'lib/math/gcd.c'
        if hashlib.sha256(gcd_source.read_bytes()).hexdigest()!=GCD_SHA256:
            raise ValueError('gcd.c differs from the pinned upstream source; refusing an altered fixture')
        patch=ROOT/'linux/native/patches/0001-native-gcd.patch'
        cc=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
        asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
        vm=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
        pairs=[(0,0),(0,R-1),(R-1,0),(1,R-1),(3**26,3),
               (MAX,MAX+1),(R-1,R-2),(4,6),(3**13,3**15),
               (3**26-1,3**26+1),(R-1,R-1),(2,3**26),
               (729,6561),(2*3**26,3**26)]
        generator=random.Random(327729)
        pairs += [(generator.randrange(R),generator.randrange(R)) for _ in range(8)]
        args.output.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='k3-upstream-lcm-') as directory:
            scratch=Path(directory);include=scratch/'include/linux';include.mkdir(parents=True)
            patched=scratch/'patched';patched_source=patched/'lib/math/gcd.c'
            patched_source.parent.mkdir(parents=True)
            patched_source.write_bytes(gcd_source.read_bytes())
            run(['git','apply','--check',str(patch)],cwd=patched)
            run(['git','apply','--whitespace=error',str(patch)],cwd=patched)
            patched_hash=hashlib.sha256(patched_source.read_bytes()).hexdigest()
            run(['git','apply','--reverse','--check',str(patch)],cwd=patched)
            for name,content in HEADERS.items():(include/name).write_text(content)
            native_includes=ROOT/'linux/native/include'
            preprocessor=[os.environ.get('K3CPP','cc'),'-E','-P','-undef','-nostdinc',
                          '-D__K3_NATIVE_T27__=1','-I'+str(scratch/'include'),'-I'+str(native_includes)]
            files=[('lcm',source),('linux-gcd',patched_source),('gcd',ROOT/'linux/native/lib/gcd.c')]
            main_source=scratch/'harness.c';main_source.write_text(harness(pairs));files.append(('harness',main_source))
            objects=[]
            for name,cfile in files:
                unit=scratch/(name+'.i');run(preprocessor+[str(cfile)],unit)
                assembly=args.output/(name+'.s');obj=args.output/(name+'.k3o')
                command=[cc,'--link-symbols','--stack','2000000',str(unit),'-o',str(assembly)]
                if name!='harness':command.append('--no-startup')
                run(command);run([asm,'-r',str(assembly),'-o',str(obj)]);objects.append(obj)
            preceding=sum(len(json.loads(obj.read_text())['words']) for obj in objects[:-1])
            offset=next(s['offset'] for s in json.loads(objects[-1].read_text())['symbols'] if s['name']=='g_a')
            executions=[]
            for index,base in enumerate((2**32+3,MAX-1-preceding-offset)):
                image=args.output/f'lcm-{index}.k3b';mapping=args.output/f'lcm-{index}.json'
                run([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',asm,'--base',str(base),
                     '--map',str(mapping),'-o',str(image),*map(str,objects)])
                result=run([vm,'--stack','2000000','-s','100000000','-d',str(image)])
                if not all(x in result.stdout for x in ('r0 = 42\n','r7 = 2000000\n','status=halted')):
                    raise ValueError('native upstream math result mismatch: '+result.stdout)
                (args.output/f'lcm-{index}.log').write_text(result.stdout)
                executions.append({'base':base,'exit':result.returncode,'output':result.stdout})
            run(['git','apply','--reverse',str(patch)],cwd=patched)
            if patched_source.read_bytes()!=gcd_source.read_bytes():
                raise ValueError('native gcd patch did not reverse byte for byte')
        report={'upstream_version':json.loads((ROOT/'linux/upstream.json').read_text())['version'],
                'source':'lib/math/lcm.c','source_sha256':SOURCE_SHA256,'whole_source_unmodified':True,
                'abi':'t27-word-v1','dependency':'native branch of real Linux gcd.c and independent k3t_gcd',
                'adapted_gcd':{'original_sha256':GCD_SHA256,'patched_sha256':patched_hash,
                               'patch_sha256':hashlib.sha256(patch.read_bytes()).hexdigest(),
                               'native_guard':'__K3_NATIVE_T27__','reverse_byte_exact':True},
                'oracle':'Python arbitrary-precision math.gcd/math.lcm; unsigned results modulo 3^27',
                'vectors':len(pairs),'results_per_vector':4,'executions':executions,
                'upstream_headers_compiled':False,'is_kernel_build':False,'is_linux_boot':False}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print(f'upstream lcm.c: {len(pairs)} natural-word vectors, 4 results each, 2 native placements; passed')
        print('LCM unchanged; real Linux GCD has a reversible native branch. No kernel build or boot asserted.')
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        print('test_upstream_lcm: '+str(error),file=sys.stderr);return 1

if __name__=='__main__':sys.exit(main())
