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
    text='#include <generated/bounds.h>\n#include <linux/align.h>\n#include <linux/pfn.h>\n#include <linux/mm_types_task.h>\n#include <linux/overflow.h>\n#include <linux/limits.h>\n#include <linux/preempt.h>\n#include <linux/swab.h>\n#include <asm/io.h>\n#include <asm/pgtable.h>\n#include <linux/signal_types.h>\n#include <asm/uaccess.h>\n#include <asm/k3_div54.h>\n#include <k3/control.h>\n#include <linux/atomic.h>\n#include <asm/irqflags.h>\n#include <asm/bitops.h>\n#include <generated/asm-offsets.h>\n'
    for name,values in [('old',[x for x,y in pairs]),('delta',[y for x,y in pairs]),('sum',[(x+y+M)%R-M for x,y in pairs])]:
        text+='int '+name+'['+str(len(values))+']={'+','.join(map(str,values))+'};\n'
    text+='''atomic_t counter;atomic_long_t wide;unsigned long flags[3];
pte_t leaf;__u16 wire[2];sigset_t signal_mask;__k3_u54 numerator,divisor,quotient,remainder;int copy_value;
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

 if(SS_DISABLE!=3 || SS_AUTODISARM!=9 || _NSIG!=64 || _NSIG_WORDS!=3 || sizeof(sigset_t)!=3 || sizeof(struct sigaction)!=5 || sizeof(struct sigcontext)!=14 || sizeof(siginfo_t)!=128)return -14;
 set_bit(26,signal_mask.sig);set_bit(27,signal_mask.sig);set_bit(63,signal_mask.sig);
 if(!test_bit(26,signal_mask.sig) || !test_bit(27,signal_mask.sig) || !test_bit(63,signal_mask.sig) || hweight_long(SA_NOCLDSTOP+SA_NOCLDWAIT+SA_SIGINFO+SA_ONSTACK+SA_RESTART+SA_NODEFER+SA_RESETHAND+SA_UNSUPPORTED+SA_EXPOSE_TAGBITS+SA_IMMUTABLE)!=10)return -15;
 numerator.low=7625597484986UL;numerator.high=7625597484986UL;divisor.low=7625597484986UL;divisor.high=0;
 k3_u54_divmod(&numerator,&divisor,&quotient,&remainder);
 if(quotient.low!=1 || quotient.high!=1 || remainder.low!=0 || remainder.high!=0 || do_div(numerator,7625597484986UL)!=0 || numerator.low!=1 || numerator.high!=1)return -16;
 if(raw_copy_from_user(&copy_value,(void *)59049,1)!=1 || access_ok((void *)59049,1))return -17;
 if(k3t_write(1,1)!=0 || !k3t_command(4))return -18;
 unsigned long addresses[2]={59049UL,7625597484258UL};int j=0;
 while(j<2){int *p=(int *)addresses[j];
 if(!k3t_map(0,(int)p,4782969+j*729,3) || !k3t_map(1,(int)p,4782969+j*729,11))return -19;
 *p=-3812798742493;k3_uaccess_set_asid(1);arch_local_irq_enable();
 if(raw_copy_from_user(&copy_value,p,1) || copy_value!=-3812798742493 || arch_irqs_disabled())return -20;
 const int *read_only=p;
 if(__get_user(copy_value,read_only) || copy_value!=-3812798742493)return -27;
 if(__put_user(42,p) || *p!=42 || __get_user(copy_value,p) || copy_value!=42)return -21;
 if(!k3t_unmap(1,(int)p) || !k3t_map(1,(int)p,4782969+j*729,9))return -22;
 if(raw_copy_to_user(p,&copy_value,1)!=1 || *p!=42)return -23;
 if(access_ok((void *)-1,2) || !access_ok((void *)-1,1))return -24;
 k3_uaccess_set_asid(0);if(raw_copy_from_user(&copy_value,p,1)!=1)return -25;j++;}
 if(raw_copy_from_user(0,0,0)!=0)return -26;
 if(sizeof(struct page_frag)!=3 || sizeof(struct page_frag_cache)!=5 || PAGE_FRAG_CACHE_MAX_SIZE!=32805 || PAGE_FRAG_CACHE_MAX_ORDER!=4 || ALLOC_SPLIT_PTLOCKS)return -28;
 if(PFN_DOWN(7625597484986UL)!=10460353202UL || PFN_UP(7625597484986UL)!=10460353203UL || PFN_PHYS(10460353202UL)!=7625597484258UL || PHYS_PFN(7625597484258UL)!=10460353202UL)return -29;
 if(ALIGN(13UL,9UL)!=18UL || ALIGN_DOWN(13UL,9UL)!=9UL || !IS_ALIGNED(729UL,9UL) || __ALIGN_MASK(13UL,8UL)!=18UL)return -30;
 unsigned long size=0,a=SIZE_MAX,b=1;if(!check_add_overflow(a,b,&size) || size!=0 || size_add(a,b)!=SIZE_MAX)return -31;
 if(INT_MIN!=-3812798742493 || LONG_MAX!=3812798742493 || type_max(unsigned char)!=19682 || type_min(short)!=-193710244)return -32;
 preempt_count_set(0);__preempt_count_add(HARDIRQ_OFFSET);if(interrupt_context_level()!=2 || !in_hardirq())return -33;__preempt_count_sub(HARDIRQ_OFFSET);
 set_preempt_need_resched();if(!should_resched(0))return -34;clear_preempt_need_resched();
 arch_local_irq_disable();int *io=ioremap(6000,19);if(!io || (unsigned long)io==6000)return -35;k3_iowrite_word(42,io+12);if(k3_ioread_word(io+12)!=42)return -36;iounmap(io);
 if(!k3_pte_make(10460353202UL,PAGE_KERNEL,&leaf) || !k3_pte_apply(0,43046721,&leaf))return -37;*(int *)43046721=42;if(*(int *)43046721!=42 || !k3_pte_remove(0,43046721))return -38;
 if(ioremap_page_range(43046721,43047450,4782969,PAGE_KERNEL))return -39;*(int *)43046721=43;if(*(int *)43046721!=43 || !k3_pte_remove(0,43046721))return -40;
 wire[0].octets[0]=1;wire[0].octets[1]=255;wire[1].octets[0]=7;wire[1].octets[1]=9;swab16_array(wire,2);
 if(wire[0].octets[0]!=255 || wire[0].octets[1]!=1 || wire[1].octets[0]!=9 || wire[1].octets[1]!=7)return -41;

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
    result={'full_prepare_complete':report['full_prepare_complete'],'full_prepare_exit':report['stages'][1]['exit'],'bounds':bounds,'offsets':offsets,'native_kernel_object_count':sum(len(s['objects']) for s in report['kernel_objects']),'atomic_oracle_pairs':len(pairs),'native_mmio_page_irq_verified':True,'native_alignment_size_swab_verified':True,'native_wide_division_verified':True,'native_signal_layouts_verified':True,'native_user_copy_permissions_verified':True,'executions':executions,'is_linux_boot':False}
    (work/'verified-stages.json').write_text(json.dumps(result,indent=2)+'\n')
    print('Actual upstream bounds and native offsets verified; '+str(result['native_kernel_object_count'])+' real architecture objects, 49 atomic oracle pairs, native MMIO/page/IRQ/size/swab and division/signal/uaccess checks, two guest executions passed; full prepare exit '+str(result['full_prepare_exit']))
    return 0
if __name__=='__main__':
    try:sys.exit(main())
    except (OSError,ValueError,subprocess.SubprocessError) as error:print(error,file=sys.stderr);sys.exit(1)
