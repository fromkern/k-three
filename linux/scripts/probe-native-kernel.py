#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Actual configured upstream prepare and architecture-object probes.

A failed prepare remains a failed stage/exit even when independent native
architecture objects build. No generated constants or source files are replaced.
"""
from pathlib import Path
import argparse,hashlib,json,os,subprocess,sys
ROOT=Path(__file__).resolve().parents[2]
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream',required=True,type=Path)
    parser.add_argument('--workdir',required=True,type=Path)
    args=parser.parse_args();work=args.workdir.resolve()
    command=[sys.executable,str(ROOT/'linux/scripts/probe-native-prepare.py'),'--upstream',str(args.upstream.resolve()),'--workdir',str(work)]
    prepare=subprocess.run(command,check=False)
    if not (work/'report.json').is_file():return prepare.returncode or 1
    report=json.loads((work/'report.json').read_text());report['full_prepare_complete']=prepare.returncode==0
    report['kernel_objects']=[]
    if not report['stages'] or report['stages'][0]['exit']:return prepare.returncode or 1
    source=work/'source';out=work/'out'
    include_paths=[source/'arch/k3/include',out/'arch/k3/include/generated',source/'include',out/'include',source/'arch/k3/include/uapi',out/'arch/k3/include/generated/uapi',source/'include/uapi',out/'include/generated/uapi']
    includes=' '.join('-I'+str(p) for p in include_paths)+' -include '+str(source/'include/linux/kconfig.h')
    cflags='--k3-object-format=elf-sections -O0 -ffreestanding -fno-builtin -fno-strict-overflow -Wall -Wextra -Wno-sign-compare -Wno-shift-negative-value -Werror=strict-prototypes'
    base=['make','-rR','-f',str(out/'include/config/auto.conf'),'-f',str(source/'scripts/Makefile.build'),
          'srctree='+str(source),'srcroot='+str(source),'VPATH='+str(source),'building_out_of_srctree=1','objtree=.','need-builtin=1',
          'CC='+str(ROOT/'tools/k3-linux-cc'),'HOSTCC='+os.environ.get('HOSTCC','cc'),'AWK=awk','CONFIG_SHELL=/bin/sh',
          'KBUILD_CPPFLAGS=-D__KERNEL__','KBUILD_CFLAGS='+cflags,'KBUILD_AFLAGS=--k3-object-format=elf-sections',
          'LINUXINCLUDE='+includes,'V=1']
    stages=[('arch-primitives','arch/k3/lib',['bitmap_native.o','find_native.o','alloc_math.o','wire_bits.o','swab_native.o','size_native.o','pgtable_native.o','mmio.o','page_linux.o','preempt.o','bitops.o','math.o','div54.o','uaccess_linux.o','irqflags.o','atomic_linux.o']),
            ('arch-native-runtime','arch/k3/lib/native',['control.o','atomic.o','page.o','string.o','uaccess.o']),
            ('arch-entry-object','arch/k3/kernel',['entry.o'])]
    for name,directory,targets in stages:
        cmd=[*base,'obj='+directory,*[directory+'/'+t for t in targets]];log=work/(name+'.log')
        with log.open('w') as stream:r=subprocess.run(cmd,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=300,check=False)
        entry={'stage':name,'command':cmd,'exit':r.returncode,'log':str(log),'objects':[]}
        if not r.returncode:
            sys.path.insert(0,str(ROOT/'tools'));from k3ld import read_object
            for target in targets:
                path=out/directory/target;obj=read_object(path)
                if obj['version']!=2:raise ValueError('architecture object is not sectioned native code')
                entry['objects'].append({'path':str(path),'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'word_count':len(obj['words']),'sections':obj['sections']})
        report['kernel_objects'].append(entry)
        print(name+': exit '+str(r.returncode),flush=True)
    report['is_upstream_kernel_build']=False;report['is_linux_boot']=False
    (work/'kernel-report.json').write_text(json.dumps(report,indent=2)+'\n')
    return prepare.returncode or next((s['exit'] for s in report['kernel_objects'] if s['exit']),0)
if __name__=='__main__':sys.exit(main())
