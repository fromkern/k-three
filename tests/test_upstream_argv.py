#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Compile and execute the complete, unmodified pinned Linux lib/argv_split.c.

The isolated component ABI supplies a real bounded native first-fit allocator and string helpers.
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
SOURCE_SHA256='7ef3fe31c583e1e0d675e7eade7aa50bc5d3506c5ee706c77967776f4fdd5468'
R=3**27
MAX=(R-1)//2
HEADERS={'kernel.h': 'typedef _Bool bool;typedef int gfp_t;\n#define true 1\n#define false 0\n#define NULL 0\n#define KMALLOC_MAX_SIZE 128\n', 'ctype.h': 'int isspace(int c);\n', 'string.h': 'char *kstrndup(const char *source,int limit,gfp_t flags);\n', 'slab.h': 'void *kmalloc_array(int count,int words,gfp_t flags);void kfree(void *memory);\n', 'export.h': '#define EXPORT_SYMBOL(symbol)\n'}
HARNESS=(ROOT/'tests/fixtures/upstream_argv_harness.c').read_text()

def run(command,output=None):
    result=subprocess.run(command,capture_output=True,text=True,timeout=60,check=False)
    if output is not None: output.write_text(result.stdout)
    if result.returncode:
        raise ValueError(f'command failed ({result.returncode}): {command}\n{result.stdout}\n{result.stderr}')
    return result

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream',required=True,type=Path)
    parser.add_argument('--output',type=Path,default=ROOT/'build/upstream-argv')
    args=parser.parse_args()
    try:
        source=args.upstream/'lib/argv_split.c'
        data=source.read_bytes()
        if hashlib.sha256(data).hexdigest()!=SOURCE_SHA256:
            raise ValueError('argv_split.c differs from the pinned upstream source; refusing an altered fixture')
        cc=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
        asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
        vm=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
        args.output.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='k3-upstream-argv-') as directory:
            scratch=Path(directory);include=scratch/'include/linux';include.mkdir(parents=True)

            for name,content in HEADERS.items(): (include/name).write_text(content)
            unit=scratch/'argv.c'
            run([os.environ.get('K3CPP','cc'),'-E','-P','-undef','-nostdinc',
                 '-I'+str(scratch/'include'),str(source)],unit)
            harness=scratch/'harness.c';harness.write_text(HARNESS)
            objects=[]
            for name,cfile in [('argv',unit),('harness',harness)]:
                assembly=args.output/(name+'.s');obj=args.output/(name+'.k3o')
                command=[cc,'--link-symbols','--stack','2000000',str(cfile),'-o',str(assembly)]
                if name=='argv':command.append('--no-startup')
                run(command);run([asm,'-r',str(assembly),'-o',str(obj)]);objects.append(obj)
            harness_metadata=json.loads(objects[1].read_text())
            offset=next(s['offset'] for s in harness_metadata['symbols'] if s['name']=='g_arena')
            upstream_words=len(json.loads(objects[0].read_text())['words'])
            # A second placement puts the actual allocation across the T27 cut.
            bases=[2**32+3,MAX-1-upstream_words-offset]
            results=[]
            for index,base in enumerate(bases):
                image=args.output/f'argv-{index}.k3b';mapping=args.output/f'argv-{index}.json'
                run([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',asm,'--base',str(base),
                     '--map',str(mapping),'-o',str(image),*map(str,objects)])
                result=run([vm,'--stack','2000000','-d',str(image)])
                if not all(x in result.stdout for x in ('r0 = 42\n','r7 = 2000000\n','status=halted')):
                    raise ValueError('native upstream component result mismatch: '+result.stdout)
                (args.output/f'argv-{index}.log').write_text(result.stdout)
                results.append({'base':base,'exit':result.returncode,'output':result.stdout})
        report={'upstream_version':json.loads((ROOT/'linux/upstream.json').read_text())['version'],
                'source':'lib/argv_split.c','source_sha256':SOURCE_SHA256,
                'whole_source_unmodified':True,'abi':'t27-word-v1',
                'header_scope':'isolated component ABI, bounded native first-fit allocator and string helpers',
                'upstream_headers_compiled':False,'is_kernel_build':False,'is_linux_boot':False,
                'cases':['whitespace splitting and release','all whitespace','optional argc',
                         'string allocation failure','array allocation failure frees string'],
                'executions':results}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print('upstream argv_split.c: 5 cases at 2 native placements, including the T27 pointer cut; passed')
        print('Complete source unchanged; isolated component ABI. No upstream kernel build or boot asserted.')
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        print('test_upstream_argv: '+str(error),file=sys.stderr);return 1

if __name__=='__main__':sys.exit(main())
