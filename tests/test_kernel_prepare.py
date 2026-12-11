#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Verify actual completed Kbuild stages and execute built architecture objects.

The full prepare exit is reported independently, never converted into success.
"""
from pathlib import Path
import argparse,json,os,random,re,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--workdir',type=Path,required=True);a=p.parse_args()
    work=a.workdir.resolve();report=json.loads((work/'kernel-report.json').read_text());source=work/'source';out=work/'out'
    def run(cmd,name,cwd=out):
        r=subprocess.run(list(map(str,cmd)),cwd=cwd,capture_output=True,text=True,timeout=180)
        (work/(name+'.log')).write_text(r.stdout+r.stderr)
        if r.returncode:raise ValueError(name+': '+r.stdout+r.stderr)
        return r
    def definitions(name):return {k:int(v) for k,v in re.findall(r'^#define (\w+) (-?\d+)',(out/'include/generated'/name).read_text(),re.M)}
    bounds=definitions('bounds.h');offsets=definitions('asm-offsets.h')
    # Expected native storage, independently checked by guest frame/oracle tests.
    for name,value in {'PT_SIZE':7,'PT_R0':6,'PT_R6':0,'TI_SIZE':4,'THREAD_SIZE':5,'K3_PAGE_WORDS':729}.items():
        if offsets.get(name)!=value:raise ValueError('bad native offset '+name)
    if bounds.get('NR_PAGEFLAGS')!=20 or bounds.get('MAX_NR_ZONES')!=2 or bounds.get('SPINLOCK_SIZE')!=0:raise ValueError('unexpected minimal-config upstream bounds')
    for stage in report['kernel_objects']:
        if stage['exit'] or not stage['objects']:raise ValueError('architecture stage incomplete: '+stage['stage'])
    M=(3**27-1)//2;R=3**27;rng=random.Random(270042)
    pairs=[(x,y) for x in [-M,-1,0,1,M] for y in [-M,-1,0,1,M]]+[(rng.randint(-M,M),rng.randint(-M,M)) for _ in range(24)]
    text='#include <linux/atomic.h>\n#include <asm/irqflags.h>\n#include <asm/bitops.h>\n#include <generated/asm-offsets.h>\n'
    for name,values in [('old',[x for x,y in pairs]),('delta',[y for x,y in pairs]),('sum',[(x+y+M)%R-M for x,y in pairs])]:
        text+='int '+name+'['+str(len(values))+']={'+','.join(map(str,values))+'};\n'
    text+='''atomic_t counter;atomic_long_t wide;unsigned long flags[3];
int main(void){int i=0;'''+f'while(i<{len(pairs)})'+'''{
 if(i%2)arch_local_irq_enable();else arch_local_irq_disable();
 atomic_set(&counter,old[i]);if(atomic_fetch_add(delta[i],&counter)!=old[i] || atomic_read(&counter)!=sum[i])return -1;
 if(arch_irqs_disabled()!=(i%2==0))return -2;i++;}
 arch_local_irq_disable();atomic_set(&counter,3812798742493);
 if(atomic_inc_return(&counter)!=-3812798742493 || atomic_dec_return(&counter)!=3812798742493)return -3;
 if(atomic_xchg(&counter,42)!=3812798742493 || atomic_cmpxchg(&counter,41,11)!=42 || atomic_read(&counter)!=42)return -4;
 int expected=40;if(atomic_try_cmpxchg(&counter,&expected,1) || expected!=42)return -5;
 if(!atomic_try_cmpxchg(&counter,&expected,1) || atomic_read(&counter)!=1)return -6;
 if(!atomic_dec_and_test(&counter) || atomic_inc_not_zero(&counter))return -7;
 atomic_set(&counter,-1);if(!atomic_inc_and_test(&counter) || !atomic_add_unless(&counter,2,1) || atomic_add_unless(&counter,3,2))return -8;
 if(!atomic_sub_and_test(2,&counter) || !atomic_add_negative(-1,&counter))return -9;
 atomic_long_set(&wide,3812798742493);if(atomic_long_inc_return(&wide)!=-3812798742493)return -10;
 long expect=-3812798742493;if(!atomic_long_try_cmpxchg(&wide,&expect,42) || atomic_long_read(&wide)!=42)return -11;
 set_bit(26,flags);set_bit(27,flags);if(!test_and_clear_bit(26,flags) || !test_bit(27,flags) || arch_irqs_disabled()!=1)return -12;
 if(PT_R0!=6 || PT_R6!=0 || PT_SIZE!=7 || TI_SIZE!=4 || THREAD_SIZE!=5 || K3_PAGE_WORDS!=729)return -13;
 return 42;}
'''
    unit=source/'arch/k3/lib/k3-verify.c';unit.write_text(text)
    base=[arg for arg in report['kernel_objects'][0]['command'] if not str(arg).endswith('.o')]
    cmd=[*base,'arch/k3/lib/k3-verify.o'];run(cmd,'guest-kbuild')
    entry=work/'guest-entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
    asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));vm=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
    start=work/'guest-entry.o';run([asm,'-r',entry,'-o',start],'guest-entry')
    objects=[out/'arch/k3/lib/k3-verify.o']+[Path(obj['path']) for stage in report['kernel_objects'] for obj in stage['objects']]
    executions=[]
    for address in [1000000,M+1000]:
        image=work/'guest.k3b';run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,'--base',address,start,*objects,'-o',image],'guest-link-'+str(address))
        r=run([vm,'--control','--stack','2000000','-s','100000000','-d',image],'guest-run-'+str(address))
        if 'r0 = 42\n' not in r.stdout or 'r7 = 2000000\n' not in r.stdout:raise ValueError('native guest result/frame mismatch: '+r.stdout)
        executions.append({'base':address,'exit':0})
    result={'full_prepare_complete':report['full_prepare_complete'],'full_prepare_exit':report['stages'][1]['exit'],'bounds':bounds,'offsets':offsets,'native_kernel_object_count':sum(len(s['objects']) for s in report['kernel_objects']),'atomic_oracle_pairs':len(pairs),'executions':executions,'is_linux_boot':False}
    (work/'verified-stages.json').write_text(json.dumps(result,indent=2)+'\n')
    print('Actual upstream bounds and native offsets verified; '+str(result['native_kernel_object_count'])+' real architecture objects, 49 atomic oracle pairs, two guest executions passed; full prepare exit '+str(result['full_prepare_exit']))
    return 0
if __name__=='__main__':
    try:sys.exit(main())
    except (OSError,ValueError,subprocess.SubprocessError) as error:print(error,file=sys.stderr);sys.exit(1)
