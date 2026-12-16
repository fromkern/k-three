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
    parser.add_argument('--config',choices=('defconfig','boot_defconfig'),default='defconfig')
    args=parser.parse_args();work=args.workdir.resolve()
    command=[sys.executable,str(ROOT/'linux/scripts/probe-native-prepare.py'),'--upstream',str(args.upstream.resolve()),'--workdir',str(work)]
    command.extend(['--config',args.config])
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
    stages=[('arch-primitives','arch/k3/lib',['rcu_identity.o','prandom_binary.o','task_flags.o','random_math.o','bitmap_native.o','find_native.o','alloc_math.o','wire_bits.o','swab_native.o','size_native.o','pgtable_native.o','mmio.o','page_linux.o','preempt.o','bitops.o','math.o','math54.o','log_geometry.o','cputime.o','err_identity.o','kstrtox_native.o','scale.o','cpu_masks.o','time54.o','time_wire.o','ktime.o','div54.o','uaccess_linux.o','mm_context.o','irqflags.o','atomic_linux.o']),
            ('linux-kstrtox','lib',['kstrtox.o']),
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
    # Probe the complete canonical task type as well as the closed primitives.
    # COMPILE_OFFSETS is the upstream mode used by rq-offsets.c itself. Failure
    # here is retained independently of isolated component/metadata checks.
    task_source=source/'arch/k3/lib/k3-task-layout.c'
    task_source.write_text('#define COMPILE_OFFSETS\n#include <linux/sched.h>\n'
        '_Static_assert(sizeof(((struct task_struct *)0)->flags)==2,"native task flags");\n'
        '_Static_assert(sizeof(((struct task_struct *)0)->jobctl)==3,"native job control");\n')
    task_command=[*base,'obj=arch/k3/lib','arch/k3/lib/k3-task-layout.o']
    task_log=work/'task-layout-kbuild.log'
    with task_log.open('w') as stream:
        result=subprocess.run(task_command,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=300)
    report['full_task_layout']={'command':task_command,'exit':result.returncode,'log':str(task_log)}
    print('Canonical task_struct layout: exit '+str(result.returncode),flush=True)
    # Real setup_arch has unresolved core imports until the full kernel
    # links. Do not replace register_console or boot_command_line for tests.
    setup=[*base,'obj=arch/k3/kernel','arch/k3/kernel/setup.o']
    setup_log=work/'setup-kbuild.log'
    with setup_log.open('w') as stream:
        result=subprocess.run(setup,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=300)
    info={'command':setup,'exit':result.returncode,'log':str(setup_log)}
    if not result.returncode:
        from k3ld import read_object
        obj=read_object(out/'arch/k3/kernel/setup.o')
        defined={s['name'] for s in obj['symbols']}
        info['defines_setup_arch']='fn_setup_arch' in defined
        info['external_references']=sorted({r['symbol'] for r in obj['relocations'] if r['symbol'] and r['symbol'] not in defined})
    report['early_setup']=info
    print('Native setup_arch object: exit '+str(result.returncode),flush=True)
    # Compile the actual upstream provider through Kbuild too. Compilation of
    # the adapter alone is never proof that crypto/entropy/lifecycle is ported.
    provider=[*base,'obj=drivers/char','drivers/char/random.o']
    provider_log=work/'rng-upstream-provider-kbuild.log'
    with provider_log.open('w') as stream:
        result=subprocess.run(provider,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=300)
    report['rng_upstream_provider']={'command':provider,'exit':result.returncode,'log':str(provider_log)}
    print('Actual upstream RNG provider object: exit '+str(result.returncode),flush=True)
    # The upstream random set-bit consumer imports the real bounded sampler.
    # It stays outside the closed guest until that provider can be linked.
    search=[*base,'obj=lib','lib/find_bit.o']
    search_log=work/'rng-find-bit-kbuild.log'
    with search_log.open('w') as stream:
        result=subprocess.run(search,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=300)
    consumer={'command':search,'exit':result.returncode,'log':str(search_log)}
    if not result.returncode:
        from k3ld import read_object
        obj=read_object(out/'lib/find_bit.o')
        defined={s['name'] for s in obj['symbols']}
        consumer['external_references']=sorted({r['symbol'] for r in obj['relocations'] if r['symbol'] and r['symbol'] not in defined})
    report['rng_bit_consumer']=consumer
    print('Upstream random set-bit consumer: exit '+str(result.returncode),flush=True)
    # The adapter must call real upstream RNG providers. Keep this integration
    # probe separate from the closed primitive group, and preserve unresolved
    # provider failures rather than injecting a deterministic supplier.
    cmd=[*base,'obj=arch/k3/lib','arch/k3/lib/random_linux.o'];log=work/'rng-adapter-kbuild.log'
    with log.open('w') as stream:result=subprocess.run(cmd,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=300)
    adapter={'command':cmd,'exit':result.returncode,'provider_link_complete':False,'is_rng_runtime_verified':False}
    if not result.returncode:
        from k3ld import read_object
        path=out/'arch/k3/lib/random_linux.o';obj=read_object(path)
        adapter['object']={'path':str(path),'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'word_count':len(obj['words'])}
        defined={s['name'] for s in obj['symbols']};adapter['external_references']=sorted({r['symbol'] for r in obj['relocations'] if r['symbol'] and r['symbol'] not in defined})
        entry=work/'rng-provider-entry.s';entry.write_text('.global _start\n.extern fn_get_random_long\n_start: li r7,#2000000\ncall fn_get_random_long\nhalt\n')
        start=work/'rng-provider-entry.o';asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
        subprocess.run([asm,'-r',str(entry),'-o',str(start)],check=True,capture_output=True)
        providers=[str(out/'drivers/char/random.o')] if not report['rng_upstream_provider']['exit'] else []
        adapter['provider_object_included']=bool(providers)
        link=[sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',asm,'--base','1000000',str(start),str(path),str(out/'arch/k3/lib/random_math.o'),str(out/'arch/k3/lib/prandom_binary.o'),*providers,'-o',str(work/'rng-provider.k3b')]
        linked=subprocess.run(link,capture_output=True,text=True,timeout=180)
        (work/'rng-provider-link.log').write_text(linked.stdout+linked.stderr)
        adapter.update({'provider_link_command':link,'provider_link_exit':linked.returncode,'provider_link_complete':linked.returncode==0})
    report['rng_provider_adapter']=adapter
    report['upstream_targets']=[]
    for name,target in [('rq-offsets','kernel/sched/rq-offsets.s'),('vmlinux','vmlinux')]:
        command=['make','-C',str(source),'O='+str(out),'ARCH=k3',
                 'CC='+str(ROOT/'tools/k3-linux-cc'),'LD='+str(ROOT/'tools/k3-linux-ld'),'-j2',target]
        target_log=work/(name+'.log')
        with target_log.open('w') as stream:
            try:status=subprocess.run(command,stdout=stream,stderr=subprocess.STDOUT,timeout=300).returncode
            except subprocess.TimeoutExpired:status=124
        report['upstream_targets'].append({'stage':name,'command':command,'exit':status,'log':str(target_log)})
        print(name+': exit '+str(status),flush=True)
    print('RNG provider adapter compile: '+str(adapter['exit'])+'; provider linked: '+str(adapter['provider_link_complete']),flush=True)
    report['is_upstream_kernel_build']=False;report['is_linux_boot']=False
    (work/'kernel-report.json').write_text(json.dumps(report,indent=2)+'\n')
    return (prepare.returncode or next((s['exit'] for s in report['kernel_objects'] if s['exit']),0)
            or info['exit'] or consumer['exit'] or adapter['exit'] or adapter.get('provider_link_exit',1)
            or report['rng_upstream_provider']['exit']
            or next((s['exit'] for s in report['upstream_targets'] if s['exit']),0))
if __name__=='__main__':sys.exit(main())
