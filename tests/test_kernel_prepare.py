#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Verify actual completed Kbuild stages and execute built architecture objects.

The full prepare exit is reported independently, never converted into success.
"""
from pathlib import Path
import argparse,json,os,random,re,shlex,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
def allocator_probe(src):
    """Use production page allocator functions with fixture-owned page arrays."""
    def function(signature):
        begin=src.index(signature)
        return src[begin:src.index('\n}',begin)+2]+'\n'
    def between(start,end):
        begin=src.index(start)
        return src[begin:src.index(end,begin)]
    return ''.join([
        between('static inline unsigned long *get_pageblock_bitmap(', '/**\n * get_pfnblock_bit'),
        between('/**\n * get_pfnblock_migratetype', '/**\n * set_pfnblock_bit'),
        between('#ifdef CONFIG_DEBUG_VM\nstatic int page_outside_zone_boundaries','static void bad_page('),
        function('static inline void set_buddy_order('),
        function('static inline void __add_to_free_list('),
        function('static bool k3_free_siblings('),
        function('static inline unsigned int expand('),
        between('typedef int __bitwise fpi_t;', '#define MIN_PERCPU_PAGELIST_HIGH_FRACTION'),
        between('#ifdef CONFIG_COMPACTION\nstatic inline struct capture_control',
                '/* Used for pages not on another list */'),
        function('static inline void __del_page_from_free_list('),
        function('static inline bool buddy_merge_likely('),
        function('static void set_pageblock_migratetype('),
        function('static void change_pageblock_range('),
        function('static inline void __free_one_page('),
    ])

def local_call(obj,name,first=0,last=None):
    # Same-section BRNZ is resolved by the assembler. Require a real
    # li r6, resume / brnz r6, target pair with the correct continuation.
    offsets={s['name']:s['offset'] for s in obj['symbols']}
    words=obj['words']
    for r in obj['relocations']:
        if r['offset'] < first or (last is not None and r['offset'] >= last):
            continue
        if r['symbol']==name and r['addend']==0:
            return True
        i=r['offset']
        if (r['type']!='ABS27' or i<1 or i+1>=len(words) or
            offsets.get(r['symbol'],-1)+r['addend']!=i+2):
            continue
        displacement=offsets[name]-(i+2)
        if words[i-1]==145 and words[i+1]==141+displacement*3**10:
            return True
    return False

def check_store_fixup(trace,layout,entry):
    """Only a fault at the guarded store may resume at the error return."""
    offsets={s['name']:s['offset'] for s in entry['symbols']}
    vector=layout['exports']['kernel_trap_entry']
    base=vector-offsets['kernel_trap_entry']
    store=base+offsets['guarded_store']
    failure=base+offsets['store_failed']
    instructions=[(int(pc),op) for pc,op in re.findall(
        r'^pc=(\d+)\s+(\w+).*?; asid=0 mode=kernel$',trace,re.M)]
    handlers=[i for i,(pc,_) in enumerate(instructions) if pc==vector]
    returns=[i for i,(_,op) in enumerate(instructions) if op=='ERET']
    if (len(handlers)!=1 or len(returns)!=1 or not 0<handlers[0]<returns[0]<len(instructions)-1
            or instructions[handlers[0]-1]!=(store,'STORE')
            or instructions[returns[0]+1]!=(failure,'LDI')):
        raise ValueError('missing exact supervisor store fault and ERET recovery path')

def check_unrelated_store(work,out,asm,vm,entry):
    """A faulting STORE outside the protected site must still be fatal."""
    src=work/'other-fault.s'
    src.write_text(""".global _start
.extern kernel_trap_entry
_start:
li r7, #2000000
li r0, kernel_trap_entry
setvec r0
li r0, #4784427
store r1, [r0]
halt
""")
    obj=src.with_suffix('.o')
    image=src.with_suffix('.k3b')
    link_map=src.with_suffix('.json')
    subprocess.run([asm,'-r',src,'-o',obj],check=True,timeout=180)
    subprocess.run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,
                    '--base','1000000','--map',link_map,obj,out/'arch/k3/kernel/entry.o',
                    '-o',image],check=True,timeout=180)
    vector=json.loads(link_map.read_text())['exports']['kernel_trap_entry']
    offsets={s['name']:s['offset'] for s in entry['symbols']}
    fatal=vector-offsets['kernel_trap_entry']+offsets['unhandled_trap']
    result=subprocess.run([vm,'--control','--stack','2000000','-s','100000000','-t','-d',image],
                          capture_output=True,text=True,timeout=180)
    (work/'other-fault.log').write_text(result.stdout+result.stderr)
    if (result.returncode!=2 or f'pc={fatal} reason=explicit code=-1' not in result.stdout
            or f'pc={vector} ' not in result.stderr or ' ERET ' in result.stderr):
        raise ValueError('unrelated supervisor fault did not reach the fatal trap path')

def check_version_timestamp(obj, out):
    """Compare native words with the headers produced by this Kbuild."""
    symbols={s['name']:s for s in obj['symbols'] if s['global']}
    if not {'g_linux_banner','g_init_uts_ns'}<=symbols.keys():
        raise ValueError('missing Linux timestamp providers')
    def generated(file,name):
        text=(out/'include/generated'/file).read_text()
        value=re.search(r'^#define '+name+r' (".*")$',text,re.M)
        if not value:raise ValueError('missing generated '+name)
        return json.loads(value[1]).encode()
    first=symbols['g_linux_banner']['offset']
    last=obj['words'].index(0,first)
    banner=bytes(obj['words'][first:last])
    if (not banner.startswith(b'Linux version '+generated('utsrelease.h','UTS_RELEASE')+b' ') or
        not banner.endswith(b' '+generated('utsversion.h','UTS_VERSION')+b'\n')):
        raise ValueError('kernel banner does not match the generated release and timestamp')

def check_references(obj,owner,section,public,*expected):
    """Check symbol placement and ordered references within one function."""
    sec=next(s for s in obj['sections'] if s['name']==section)
    sym=next(s for s in obj['symbols'] if s['name']==owner)
    start=sym['offset']
    end=sec['offset']+sec['size']
    if bool(sym['global'])!=public or not sec['offset']<=start<end:
        raise ValueError('invalid Linux entry placement: '+owner)
    end=min([s['offset'] for s in obj['symbols']
             if s['name'].startswith('fn_') and s['offset']>start]+[end])
    refs=iter(r['symbol'] for r in sorted(obj['relocations'],key=lambda r:r['offset'])
              if start<=r['offset']<end)
    for name in expected:
        if name not in refs:
            raise ValueError(f'missing or out-of-order {owner} relocation: '+name)

def check_kernel_entry(obj):
    check_references(obj,'fn_start_kernel','.init.text',True,
                     'fn_setup_arch','fn_parse_args','fn_sched_init','fn_early_irq_init',
                     'fn_init_IRQ','fn_time_init','fn_console_init')
    check_references(obj,'fn_rest_init','.ref.text',False)

def check_arch_entry(boot,setup,irq):
    # These checks cannot establish runtime reachability or UART delivery.
    check_references(boot,'fn_k3_boot_start','.init.text',True,
                     'fn_arch_local_irq_disable','g_init_thread_info','g_init_task',
                     'fn_k3_boot_bind_task','fn_start_kernel')
    check_references(setup,'fn_setup_arch','.init.text',True,
                     'g_k3_boot_console','fn_k3_boot_write','fn_register_console')
    offsets={s['name']:s['offset'] for s in setup['symbols']}
    console_call=next(r['offset'] for r in setup['relocations'] if r['symbol']=='fn_register_console')
    end=next(s['offset']+s['size'] for s in setup['sections'] if s['name']=='.init.text')
    if not local_call(setup,'fn_k3_boot_memory',console_call+1,end) or not local_call(
            setup,'fn_k3_protect_image',offsets['fn_k3_boot_memory'],offsets['fn_setup_arch']):
        raise ValueError('missing supervisor image protection or post-console boot memory call')
    check_references(setup,'fn_k3_protect_image','.init.text',False,
                     'fn_k3t_translate','fn_k3t_command')
    check_references(setup,'fn_k3_boot_memory','.init.text',False,
                     'g__stext','g___bss_stop','fn_k3_page_align',
                     'fn_k3t_map','fn_k3t_translate','fn_k3_guarded_store','fn_memblock_add',
                     'fn___memblock_reserve','fn_memblock_set_current_limit','g_min_low_pfn',
                     'g_max_low_pfn','g_max_pfn','g_high_memory','fn_setup_initial_init_mm',
                     'fn_free_area_init','g_max_mapnr')
    check_references(setup,'fn_k3_boot_write','.text',False,'fn_writeb')
    check_references(setup,'fn_free_initmem','.text',True,
                     'g___init_begin','g___init_end','g__edata','g___bss_start',
                     'fn_arch_local_irq_save','fn_k3t_translate','fn_k3t_write',
                     'fn_k3t_command','fn_k3t_translate','fn_arch_local_irq_restore',
                     'fn_free_initmem_default')
    check_references(setup,'fn_free_initmem_default','.k3.private',False,
                     'g___init_begin','g___init_end','fn_free_reserved_area')
    check_references(setup,'g_k3_boot_console','.bss',False)
    check_references(irq,'fn_init_IRQ','.init.text',True,
                     'fn_irq_set_chip','fn___irq_set_handler','fn_k3_install_irq')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--workdir',type=Path,required=True);a=p.parse_args()
    work=a.workdir.resolve();report=json.loads((work/'kernel-report.json').read_text());source=work/'source';out=work/'out'
    def run(cmd,name,cwd=out):
        r=subprocess.run(list(map(str,cmd)),cwd=cwd,capture_output=True,text=True,timeout=180)
        (work/(name+'.log')).write_text(r.stdout+r.stderr)
        if r.returncode:raise ValueError(name+': '+r.stdout+r.stderr)
        return r
    def definitions(name):return {k:int(v) for k,v in re.findall(r'^#define (\w+) (-?\d+)',(out/'include/generated'/name).read_text(),re.M)}
    rq_offsets=definitions('rq-offsets.h')
    if not report['full_prepare_complete'] or report['full_task_layout']['exit']:
        raise ValueError('upstream prepare or canonical task layout incomplete')
    if not rq_offsets.get('RQ_nr_pinned',0)>0:
        raise ValueError('missing upstream runqueue offset')
    bounds=definitions('bounds.h');offsets=definitions('asm-offsets.h')
    # Expected native storage, independently checked by guest frame/oracle tests.
    for name,value in {'PT_SIZE':7,'K3_FRAME_MODE':7,'K3_FRAME_SIZE':8,'PT_R0':6,'PT_R6':0,'TI_SIZE':4,'THREAD_STRUCT_SIZE':5,'K3_STACK_WORDS':6561,'K3_STACK_ORDER':2,'K3_PAGE_WORDS':729}.items():
        if offsets.get(name)!=value:raise ValueError('bad native offset '+name)
    if bounds.get('NR_PAGEFLAGS')!=20 or bounds.get('MAX_NR_ZONES')!=2 or bounds.get('SPINLOCK_SIZE')!=0:raise ValueError('unexpected minimal-config upstream bounds')
    for stage in report['kernel_objects']:
        if stage['exit'] or not stage['objects']:raise ValueError('architecture stage incomplete: '+stage['stage'])
    setup=report['early_setup']
    if setup['exit'] or not setup['defines_setup_arch'] or not {'fn_register_console','fn_writeb','g_boot_command_line'}.issubset(setup['external_references']):
        raise ValueError('native setup_arch requires the real console and kernel command line')
    consumer=report['rng_bit_consumer']
    if consumer['exit'] or not {'fn_k3_get_random_below','fn_find_nth_bit','fn_bitmap_weight','fn_find_first_bit'}.issubset(consumer['external_references']):
        raise ValueError('upstream random set-bit consumer missing native provider dependencies')
    adapter=report['rng_provider_adapter']
    if adapter['exit']:raise ValueError('native RNG adapter did not compile')
    references=adapter.get('external_references',[])
    if 'fn_k3_get_random_octets' not in references or 'fn_get_random_bytes' in references:
        raise ValueError('native storage bytes and binary crypto octets are not separated')
    M=(3**27-1)//2;R=3**27;rng=random.Random(270042)
    pairs=[(x,y) for x in [-M,-1,0,1,M] for y in [-M,-1,0,1,M]]+[(rng.randint(-M,M),rng.randint(-M,M)) for _ in range(24)]
    text='#include <linux/math64.h>\n#include <vdso/math64.h>\n#include <linux/time64.h>\n#include <asm/k3_ktime.h>\n#include <asm/k3_time_wire.h>\n#include <asm/k3_log.h>\n#include <linux/err.h>\n#include <linux/cleanup.h>\n#include <linux/errno.h>\ntypedef void *class_k3probe_t;\nDEFINE_CLASS_IS_GUARD(k3probe)\n#include <linux/sched/types.h>\n#include <asm/k3_cputime.h>\n#include <linux/thread_info.h>\n#include <asm/k3_task_flags.h>\n#include <asm/k3_prandom.h>\n#include <asm/k3_rcu.h>\nint k3_verify_task_reports(void);int k3_verify_task_runtime(void);int k3_verify_page_batch(void);int k3_verify_context(void);int k3_verify_mm_inherit(void);int k3_verify_rq(void);int k3_signal_ops(void);int k3_cap_ops(void);int k3_vtime_ops(void);int k3_xarray_ops(void);int k3_dev_ops(void);int k3_work_ops(void);int k3_address_ops(void);int k3_rate_ops(void);int k3_clock_ops(void);int k3_radix_ops(void);int k3_uevent_ops(void);int k3_boot_task_ops(void);int k3_range_ops(void);int k3_debug_ops(void);int k3_mount_ops(void);int k3_namespace_ops(void);int k3_ring_ops(void);int k3_clone_ops(void);int k3_hrtimer_ops(void);int k3_vma_ops(void);int k3_section_ops(void);int k3_slab_ops(void);int k3_wakeup_ops(void);int k3_boundary_ops(void);int k3_file_ops(void);int k3_signal_entry_ops(void);int k3_offset_ops(void);int k3_exec_ops(void);int k3_nommu_ops(void);int k3_ioport_ops(void);int k3_ioprio_ops(void);int k3_signal_time_ops(void);\n#include <linux/random.h>\n#include <uapi/linux/perf_event.h>\n#include <linux/page-flags-layout.h>\n#include <linux/hash.h>\n#include <linux/bitmap.h>\n#include <asm/k3_alloc.h>\n#include <asm/k3_find.h>\n#if defined(__LITTLE_ENDIAN_BITFIELD) || defined(__BIG_ENDIAN_BITFIELD)\n#error Native T27 must not claim binary bitfield endianness\n#endif\n#include <generated/bounds.h>\n#include <linux/align.h>\n#include <linux/pfn.h>\n#include <linux/mm_types_task.h>\n#include <linux/overflow.h>\n#include <linux/limits.h>\n#include <linux/preempt.h>\n#include <linux/swab.h>\n#include <asm/io.h>\n#include <asm/pgtable.h>\n#include <linux/signal_types.h>\n#include <asm/uaccess.h>\n#include <linux/uaccess.h>\n#include <asm/k3_div54.h>\n#include <k3/control.h>\n#include <linux/atomic.h>\n#include <asm/irqflags.h>\n#include <asm/bitops.h>\n#include <generated/asm-offsets.h>\n'
    text+='#include <linux/kstrtox.h>\n#include <linux/math.h>\n#include <linux/minmax.h>\n#include <linux/cpumask.h>\n#include <linux/smp.h>\n'
    text+='#include <linux/ktime.h>\n'
    for name,values in [('old',[x for x,y in pairs]),('delta',[y for x,y in pairs]),('sum',[(x+y+M)%R-M for x,y in pairs])]:
        text+='int '+name+'['+str(len(values))+']={'+','.join(map(str,values))+'};\n'
    text+='''atomic_t counter;atomic_long_t wide;unsigned long flags[3];
struct perf_event_attr perf_attr;struct perf_event_mmap_page perf_page;struct perf_branch_entry branch;union perf_mem_data_src mem;union perf_sample_weight weight;unsigned char query_buffer[20];
__u32 wire_bitmap[3];pte_t leaf;__u16 wire[2];sigset_t signal_mask;__k3_u54 numerator,divisor,quotient,remainder;int copy_value;
static int verify_components(void){int i=0;'''+f'while(i<{len(pairs)})'+'''{
 if(i%2)arch_local_irq_enable();else arch_local_irq_disable();
 atomic_set(&counter,old[i]);if(atomic_fetch_add(delta[i],&counter)!=old[i] || atomic_read(&counter)!=sum[i] || raw_atomic_read(&counter)!=sum[i])return -1;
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
 if(PT_R0!=6 || PT_R6!=0 || PT_SIZE!=7 || TI_SIZE!=4 || THREAD_STRUCT_SIZE!=5 || K3_PAGE_WORDS!=729 || THREAD_SIZE!=6561 || K3_STACK_WORDS!=THREAD_SIZE || K3_STACK_ORDER!=get_order(THREAD_SIZE))return -13;

 if(SS_DISABLE!=3 || SS_AUTODISARM!=9 || _NSIG!=64 || _NSIG_WORDS!=3 || sizeof(sigset_t)!=3 || sizeof(struct sigaction)!=5 || sizeof(struct sigcontext)!=14 || sizeof(siginfo_t)!=128)return -14;
 set_bit(26,signal_mask.sig);set_bit(27,signal_mask.sig);set_bit(63,signal_mask.sig);
 if(!test_bit(26,signal_mask.sig) || !test_bit(27,signal_mask.sig) || !test_bit(63,signal_mask.sig) || hweight_long(SA_NOCLDSTOP+SA_NOCLDWAIT+SA_SIGINFO+SA_ONSTACK+SA_RESTART+SA_NODEFER+SA_RESETHAND+SA_UNSUPPORTED+SA_EXPOSE_TAGBITS+SA_IMMUTABLE)!=10)return -15;
 numerator.low=7625597484986UL;numerator.high=7625597484986UL;divisor.low=7625597484986UL;divisor.high=0;
 k3_u54_divmod(&numerator,&divisor,&quotient,&remainder);
 if(quotient.low!=1 || quotient.high!=1 || remainder.low!=0 || remainder.high!=0 || do_div(numerator,7625597484986UL)!=0 || numerator.low!=1 || numerator.high!=1)return -16;
 if(raw_copy_from_user(&copy_value,(void *)59049,1)!=1 || access_ok((void *)59049,1))return -17;
 if(reciprocal_scale(7625597484986UL,43)!=42 || !in_range(0UL,7625597484986UL,2UL))return -113;
 __k3_u54 power=int_pow(3,27);
 if(power.high!=1 || power.low!=0 || int_sqrt(1764)!=42)return -114;
 char decimal[3];
 if(num_to_str(decimal,3,42,3)!=3 || decimal[0]!=' ' || decimal[1]!='4' || decimal[2]!='2')return -115;
 cpumask_t mask;
 cpumask_setall(&mask);
 if(!cpumask_test_cpu(0,&mask) || !cpumask_equal(&mask,cpumask_of(0)))return -116;
 cpumask_clear(&mask);
 if(!cpumask_empty(&mask) || !cpumask_equal(&mask,cpu_none_mask))return -117;
 if(preempt_model_preemptible() || !preempt_model_none())return -118;
 if(sizeof(call_single_data_t)!=sizeof(struct __call_single_data))return -119;
 bool enabled;
 int parsed=77;
 if(kstrtobool("on",&enabled) || !enabled || kstrtobool("OFF",&enabled) || enabled)return -107;
 if(kstrtobool("?", &enabled)!=-EINVAL || enabled)return -108;
 if(kstrtoint_from_user((const char *)59049,2,10,&parsed)!=-EFAULT || parsed!=77)return -109;
 if(kstrtoint("3812798742494",10,&parsed)!=-ERANGE || parsed!=77)return -110;
 if(k3t_write(1,1)!=0 || !k3t_command(4))return -18;
 unsigned long addresses[2]={59049UL,7625597484258UL};int j=0;
 while(j<2){int *p=(int *)addresses[j];
 if(!k3t_map(0,(int)p,4782969+j*729,3) || !k3t_map(1,(int)p,4782969+j*729,11))return -19;
 *p=-3812798742493;k3_uaccess_set_asid(1);arch_local_irq_enable();
 if(raw_copy_from_user(&copy_value,p,1) || copy_value!=-3812798742493 || arch_irqs_disabled())return -20;
 char *str=(char *)p;
 str[0]='-';str[1]='0';str[2]='x';str[3]='2';str[4]='a';
 if(kstrtoint_from_user(str,5,0,&parsed) || parsed!=-42 || arch_irqs_disabled())return -111;
 str[0]='o';str[1]='n';
 if(kstrtobool_from_user(str,2,&enabled) || !enabled)return -112;
 *p=-3812798742493;
 const int *read_only=p;
 if(__get_user(copy_value,read_only) || copy_value!=-3812798742493)return -27;
 if(__put_user(42,p) || *p!=42 || __get_user(copy_value,p) || copy_value!=42)return -21;
 p[1]=-3812798742493;p[2]=3812798742493;p[3]=73;
 if(clear_user(p+1,2) || *p!=42 || p[1] || p[2] || p[3]!=73 || arch_irqs_disabled())return -152;
 if(check_zeroed_user(p+1,2)!=1 || check_zeroed_user(p+1,3)!=0 ||
    check_zeroed_user(p+728,0)!=1 || check_zeroed_user(p+728,2)!=-EFAULT)return -260;
 int cells[2]={-99,-99};
 if(_copy_from_user(cells,p,2) || cells[0]!=42 || cells[1])return -261;
 if(_copy_to_user(p+1,cells,2) || p[1]!=42 || p[2])return -262;
 if(_copy_from_user(cells,p+728,2)!=2 || cells[0] || cells[1] || arch_irqs_disabled())return -263;
 p[728]=77;
 if(clear_user(p+728,2)!=2 || p[728]!=77)return -153;
 if(!k3t_unmap(1,(int)p) || !k3t_map(1,(int)p,4782969+j*729,9))return -22;
 if(clear_user(p,1)!=1 || *p!=42 || clear_user(p,0))return -154;
 if(_copy_to_user(p,&copy_value,1)!=1 || *p!=42 || arch_irqs_disabled())return -264;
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


 if(sizeof(struct perf_event_attr)!=176 || sizeof(struct perf_event_query_bpf)!=8 || sizeof(struct perf_event_mmap_page)!=1088 || sizeof(struct perf_branch_entry)!=24 || sizeof(union perf_mem_data_src)!=8 || sizeof(union perf_sample_weight)!=8)return -42;
 if(__builtin_offsetof(struct perf_event_attr,k3_flags)!=40 || __builtin_offsetof(struct perf_event_attr,aux_action)!=116 || __builtin_offsetof(struct perf_event_attr,config3)!=128 || __builtin_offsetof(struct perf_event_mmap_page,capabilities)!=40 || __builtin_offsetof(struct perf_event_mmap_page,data_head)!=1024 || __builtin_offsetof(union perf_sample_weight,var3_w)!=6)return -43;
 unsigned long decoded=0;int any=0;
 if(!k3_perf_attr_put(&perf_attr,PRECISE_IP,3) || !k3_perf_attr_put(&perf_attr,DISABLED,1) || !k3_perf_attr_put(&perf_attr,SIGTRAP,1))return -44;
 if(perf_attr.k3_flags.octets[0]!=1 || perf_attr.k3_flags.octets[1]!=128 || perf_attr.k3_flags.octets[2]!=1 || perf_attr.k3_flags.octets[4]!=32)return -45;
 if(!k3_perf_attr_get(&perf_attr,PRECISE_IP,&decoded) || decoded!=3 || !k3_perf_aux_put(&perf_attr,AUX_RESUME,1) || perf_attr.aux_action.octets[0]!=4)return -46;
 if(!k3_perf_cap_put(&perf_page,CAP_USER_TIME,1) || perf_page.capabilities.octets[0]!=8)return -47;
 perf_page.capabilities.octets[7]=128;if(!k3_perf_cap_any(&perf_page,CAP_____RES,&any) || any!=1)return -48;
 if(!k3_perf_branch_put(&branch,CYCLES,65535) || !k3_perf_branch_put(&branch,MISPRED,1) || !k3_perf_branch_put(&branch,PRIV,7))return -49;
 if(branch.k3_info.octets[0]!=241 || branch.k3_info.octets[1]!=255 || branch.k3_info.octets[2]!=15 || branch.k3_info.octets[3]!=192 || branch.k3_info.octets[4]!=1)return -50;
 if(!k3_perf_mem_put(&mem,MEM_LVL_NUM,15) || !k3_perf_mem_put(&mem,MEM_HOPS,5) || !k3_perf_mem_get(&mem,MEM_HOPS,&decoded) || decoded!=5)return -51;
 if(!k3_wire_put(weight.full.octets,8,0,32,4294967295UL) || !k3_wire_put(weight.full.octets,8,32,16,65535) || weight.var1_dw.octets[3]!=255 || weight.var2_w.octets[1]!=255)return -52;
 unsigned int context=0;if(!k3_perf_context_encode(weight.full.octets,K3_PERF_CONTEXT_KERNEL) || weight.full.octets[0]!=128 || weight.full.octets[7]!=255 || !k3_perf_context_decode(weight.full.octets,&context) || context!=K3_PERF_CONTEXT_KERNEL)return -53;
 struct perf_event_query_bpf *query=(struct perf_event_query_bpf *)query_buffer;query->ids[2].octets[3]=255;if(query_buffer[19]!=255)return -54;
 if(PERF_SAMPLE_TIME!=4 || PERF_SAMPLE_WEIGHT_STRUCT!=16777216UL || PERF_SAMPLE_BRANCH_KERNEL!=2 || PERF_SAMPLE_WEIGHT_TYPE!=16793600UL || PERF_SAMPLE_BRANCH_PLM_ALL!=7)return -55;
 if(PERF_EVENT_IOC_ENABLE!=9216UL || PERF_EVENT_IOC_PERIOD!=1074275332UL || PERF_EVENT_IOC_ID!=2147558407UL || PERF_EVENT_IOC_QUERY_BPF!=3221300234UL)return -56;
 if(ZONES_WIDTH!=1 || NR_UNUSED_PAGEFLAG_BITS!=6 || k3_gfp_zone(30UL)!=1 || hash_long(7625597484986UL,27)!=4712878430248UL)return -57;
 unsigned long scan_a[2]={2541865828330UL,1UL};unsigned long scan_b[2]={2541865828329UL,1UL};
 if(find_next_and_bit(scan_a,scan_b,28,1)!=26 || find_next_andnot_bit(scan_a,scan_b,28,0)!=0 || find_last_bit(scan_a,28)!=27 || find_nth_and_bit(scan_a,scan_b,28,1)!=27)return -58;
 unsigned char scan_wire[2]={128,1};if(find_next_bit_le(scan_wire,16,0)!=7 || find_next_zero_bit_le(scan_wire,9,7)!=9)return -59;
 DECLARE_BITMAP(native_decl,28);unsigned long bm_a[3],bm_b[3];
 if(sizeof(native_decl)!=2 || BITS_TO_LONGS(7625597484986UL)!=282429536481UL)return -60;
 bitmap_fill(bm_a,28);bitmap_copy_clear_tail(bm_b,bm_a,28);
 if(bm_b[0]!=3812798742493UL || bm_b[1]!=1UL || bitmap_weight(bm_b,28)!=28)return -61;
 bitmap_zero(bm_a,81);bitmap_set(bm_a,25,5);bitmap_shift_left(bm_a,bm_a,1,81);
 if(bitmap_weight(bm_a,81)!=5 || bitmap_read(bm_a,26,5)!=121UL)return -62;
 bitmap_to_arr32(wire_bitmap,bm_a,81);bitmap_zero(bm_b,81);bitmap_from_arr32(bm_b,wire_bitmap,81);
 if(!bitmap_equal(bm_a,bm_b,81))return -63;
 unsigned long tail_map[1]={5083731656659UL},tail_index,total_indices=0;
 for_each_set_bit(tail_index,tail_map,1){total_indices+=tail_index+1;}
 if(total_indices!=1 || find_next_and_bit(tail_map,tail_map,1,0)!=0)return -64;
 unsigned char random_octets[6]={0,0,0,0,0,0};unsigned long random_value=123;
 if(k3_random_word_candidate(random_octets,&random_value)!=1 || random_value!=0)return -65;
 random_octets[0]=186;random_octets[1]=127;random_octets[2]=7;random_octets[3]=121;random_octets[4]=239;random_octets[5]=6;
 if(k3_random_word_candidate(random_octets,&random_value)!=1 || random_value!=7625597484986UL)return -66;
 random_octets[0]=187;random_value=123;
 if(k3_random_word_candidate(random_octets,&random_value)!=0 || random_value!=123)return -67;
 if(k3_random_below_candidate(7625597484986UL,3812798742494UL,&random_value)!=1 || random_value!=3812798742492UL)return -68;
 random_value=123;if(k3_random_below_candidate(3812798742492UL,3812798742494UL,&random_value)!=0 || random_value!=123)return -69;
 unsigned long exchange=7625597484986UL,expected_word=1;
 arch_local_irq_disable();if(try_cmpxchg(&exchange,&expected_word,42UL) || expected_word!=7625597484986UL || exchange!=7625597484986UL || !arch_irqs_disabled())return -70;
 arch_local_irq_enable();if(!try_cmpxchg(&exchange,&expected_word,42UL) || expected_word!=7625597484986UL || exchange!=42UL || arch_irqs_disabled())return -71;
 if(xchg(&exchange,7625597484986UL)!=42UL || exchange!=7625597484986UL || cmpxchg(&exchange,7625597484986UL,43UL)!=7625597484986UL || exchange!=43UL)return -72;
 int *pointer=(int *)7625597484986UL,*expected_pointer=(int *)3812798742494UL;
 if(try_cmpxchg(&pointer,&expected_pointer,(int *)1) || (unsigned long)expected_pointer!=7625597484986UL)return -73;
 if(!try_cmpxchg(&pointer,&expected_pointer,(int *)3812798742494UL) || (unsigned long)pointer!=3812798742494UL || (unsigned long)xchg(&pointer,(int *)1)!=3812798742494UL || pointer!=(int *)1)return -74;
 unsigned char tryte_octets[2]={168,230},tryte_value=0;
 if(k3_random_tryte_candidate(tryte_octets,&tryte_value)!=1 || tryte_value!=19682)return -75;
 tryte_octets[0]=86;tryte_octets[1]=25;tryte_value=123;
 if(k3_random_tryte_candidate(tryte_octets,&tryte_value)!=0 || tryte_value!=123)return -76;
 struct k3_task_flags task_state,task_saved;struct k3_jobctl job;
 k3_task_flags_zero(&task_state);k3_task_flags_set(&task_state,&PF_SUSPEND_TASK);
 k3_task_flags_copy(&task_saved,&task_state);
 unsigned int scope=k3_task_flag_scope_save(&task_state,&PF_MEMALLOC_PIN);
 if(sizeof(task_state)!=2 || !scope || task_state.words[0] || task_state.words[1]!=84)return -77;
 k3_task_flag_scope_restore(&task_state,&PF_MEMALLOC_PIN,scope);
 if(task_state.words[1]!=81 || !k3_task_flags_test(&task_state,&PF_SUSPEND_TASK))return -78;
 k3_task_flags_zero(&job.flags);job.stop_signal=65535;k3_task_flags_set(&job.flags,&k3_pf_masks[27]);
 if(sizeof(job)!=3 || job.flags.words[0] || job.flags.words[1]!=1 || job.stop_signal!=65535)return -79;
 if(k3_verify_task_reports()!=42)return -80;
 if(k3_verify_task_runtime()!=42)return -134;
 if(k3_verify_page_batch()!=42)return -135;
 int ctx_result=k3_verify_context();
 if(ctx_result!=42)return ctx_result;
 if(k3_verify_mm_inherit()!=42)return -136;
 if(k3_verify_rq()!=42)return -137;
 if(k3_signal_ops())return -138;
 if(k3_cap_ops()!=42)return -139;
 if(k3_vtime_ops())return -140;
 if(k3_xarray_ops())return -141;
 if(k3_dev_ops())return -142;
 if(k3_work_ops())return -143;
 if(k3_address_ops())return -144;
 if(k3_rate_ops())return -145;
 if(k3_clock_ops())return -146;
 if(k3_radix_ops())return -147;
 if(k3_uevent_ops())return -148;
 if(k3_boot_task_ops())return -149;
 if(k3_range_ops())return -150;
 if(k3_debug_ops())return -151;
 if(k3_mount_ops())return -155;
 if(k3_namespace_ops())return -156;
 if(k3_ring_ops())return -157;
 if(k3_clone_ops())return -158;
 if(k3_hrtimer_ops())return -159;
 struct rnd_state prng;__u64 seed;__u32 sample;int byte=0;
 while(byte<8){seed.octets[byte]=0;byte++;}k3_prandom_seed_state(&prng,&seed);k3_prandom_u32_state(&prng,&sample);
 if(sample.octets[0]!=32 || sample.octets[1]!=8 || sample.octets[2]!=24 || sample.octets[3]!=0)return -81;
 if(k3_rcu_head_unqueued==0)return -82;
 if(arch_irqs_disabled())return -83;
 __k3_u54 ma,mb,mc,mo;ma.low=0;ma.high=1;mb.low=0;mb.high=1;mc.low=1;mc.high=0;
 if(!k3_u54_muladd_shr(&ma,&mb,&mc,27,&mo) || mo.low!=0 || mo.high!=1)return -84;
 mo.low=17;mo.high=19;
 if(k3_u54_muladd_shr(&ma,&mb,&mc,0,&mo) || mo.low!=17 || mo.high!=19)return -85;
 if(!k3_u54_muldiv(&ma,&mb,&ma,&mo) || mo.low!=0 || mo.high!=1)return -86;
 ma.low=7625597484986UL;ma.high=7625597484986UL;mb.low=2;mb.high=0;
 k3_u54_div_round(&ma,&mb,K3_DIV_UP,&mo);
 if(mo.low!=3812798742493UL || mo.high!=3812798742493UL)return -87;
 struct timespec64 stamp;ktime_t instant;
 if(sizeof(time64_t)!=2 || sizeof(stamp)!=3 || sizeof(struct __kernel_timespec)!=3)return -88;
 instant.low=-1;instant.high=0;
 k3_ktime_to_timespec64(&instant,&stamp);
 if(stamp.tv_sec.low!=-1 || stamp.tv_sec.high || stamp.tv_nsec!=999999999)return -89;
 ma.low=1;ma.high=0;
 if(!k3_timespec64_add_ns(&stamp,&ma) || !timespec64_is_epoch(&stamp))return -90;
 k3_ktime_to_us(&instant,&instant);
 if(instant.low || instant.high)return -91;
 __s64 external_ns;
 instant.low=-1;
 if(!k3_time_encode_le64(&instant,&external_ns) || external_ns.octets[7]!=255)return -92;
 instant.low=0;
 if(!k3_time_decode_le64(&external_ns,&instant) || instant.low!=-1 || instant.high)return -93;
 unsigned long log_length;
 if(!k3_log_parse_size("128K",&log_length) || k3_log_capacity(log_length)!=177147UL)return -94;
 if(k3_log_order(177147UL)!=11 || K3_LOG_ID(K3_LOG_PACK(6560UL,3))!=6560UL)return -95;
 struct thread_info *saved_ti=current_thread_info();
 struct thread_info temp_ti={0};int bit_number=TIF_NEED_RESCHED;
 k3_preempt_bind(&temp_ti);
 set_thread_flag(TIF_NOTIFY_SIGNAL);
 if(read_thread_flags()!=81 || !tif_test_bit(TIF_NOTIFY_SIGNAL))return -163;
 set_thread_flag(TIF_SYSCALL_TRACE);
 if(read_thread_flags()!=324)return -170;
 clear_ti_thread_flag(&temp_ti,TIF_SYSCALL_TRACE);
 if(read_thread_flags()!=81)return -171;
 clear_thread_flag(TIF_NOTIFY_SIGNAL);
 set_thread_flag(TIF_SIGPENDING);set_thread_flag(TIF_NEED_RESCHED);
 if(!tif_test_bit(bit_number++) || bit_number!=2 || !tif_need_resched())return -96;
 preempt_fold_need_resched();
 if(read_thread_flags()!=4 || !should_resched(0))return -97;
 clear_preempt_need_resched();
 preempt_fold_need_resched();
 if(tif_need_resched() || read_ti_thread_flags(&temp_ti)!=1)return -98;
 k3_preempt_bind(saved_ti);
 struct task_cputime cpu_time;
 if(sizeof(cpu_time)!=6)return -99;
 cpu_time.utime.low=2;cpu_time.utime.high=0;
 cpu_time.stime.low=1;cpu_time.stime.high=0;
 cpu_time.sum_exec_runtime.low=0;cpu_time.sum_exec_runtime.high=3;
 ma.low=0;ma.high=0;mb.low=0;mb.high=0;
 if(!k3_cputime_adjust(&cpu_time.utime,&cpu_time.stime,&cpu_time.sum_exec_runtime,&ma,&mb))return -100;
 if(ma.low || ma.high!=2 || mb.low || mb.high!=1)return -101;
 void *token=ERR_PTR(-4095);
 if(!IS_ERR_VALUE(token) || PTR_ERR(token)!=-4095 || !IS_ERR_OR_NULL(0))return -102;
 if(IS_ERR((void *)7625597484986UL) || !IS_ERR_VALUE(-1) || PTR_ERR_OR_ZERO(&stamp))return -103;
 if(class_k3probe_lock_err(&token)!=-4095 || class_k3probe_lock_ptr(&token))return -104;
 token=0;
 if(class_k3probe_lock_err(&token)!=-EBUSY || !__GUARD_IS_ERR(token))return -105;
 token=(void *)7625597484986UL;
 if(class_k3probe_lock_err(&token) || class_k3probe_lock_ptr(&token)!=token || __GUARD_IS_ERR(token))return -106;
 if(sizeof(struct __kernel_timex)!=49 || sizeof(struct old_timex32)!=128)return -120;
 if(ADJ_ADJTIME!=14348907U || ADJ_OFFSET_READONLY!=1594323U || STA_CLK!=14348907U)return -121;
 if(((STA_CLK|STA_PLL)&STA_CLK)!=STA_CLK || (STA_CLK&STA_PLL))return -122;
 cycles_t first=get_cycles(),second=get_cycles();
 if(first>=K3_CYCLE_MODULUS || second>=K3_CYCLE_MODULUS || first==second)return -123;
 if(msecs_to_jiffies(-1)!=MAX_JIFFY_OFFSET || msecs_to_jiffies(11)!=2)return -124;
 if(usecs_to_jiffies(7625597484986UL)!=762559749UL || jiffies_delta_to_msecs(-1)!=0)return -125;
 ma=jiffies_to_nsecs(7625597484986UL);
 if(ma.high!=9999999 || ma.low!=7625587484987UL)return -126;
 mb=nsecs_to_jiffies64(ma);
 if(mb.low!=7625597484986UL || mb.high!=0)return -127;
 ma.low=0;ma.high=0;mb.high=7625597484986UL;
 if(!time_after64(ma,mb) || time_before64(ma,mb) || !time_after_eq64(ma,ma))return -128;
 jiffies_to_timespec64(201,&stamp);
 if(stamp.tv_sec.low!=2 || stamp.tv_nsec!=10000000 || timespec64_to_jiffies(&stamp)!=201)return -129;
 stamp.tv_nsec++;
 if(timespec64_to_jiffies(&stamp)!=202)return -130;
 stamp.tv_sec.low=-2;stamp.tv_nsec=999999999;
 instant=timespec64_to_ktime(stamp);
 if(instant.low!=-1000000001 || instant.high || ktime_divns(instant,1000000000).low!=-1)return -131;
 stamp=ktime_to_timespec64(instant);
 if(stamp.tv_sec.low!=-2 || stamp.tv_nsec!=999999999 || timespec64_to_jiffies(&stamp)!=MAX_JIFFY_OFFSET)return -132;
 ma=k3_ktime_unsigned_ns(instant);
 if(ma.high!=7625597484986UL || ma.low!=7624597484986UL)return -133;
 return 42;}
int main(void){
 if(k3_vma_ops())return -160;
 if(k3_section_ops())return -161;
 if(k3_signal_time_ops())return -162;
 if(k3_ioport_ops())return -164;
 if(k3_ioprio_ops())return -165;
 if(k3_slab_ops())return -166;
 if(k3_wakeup_ops())return -167;
 if(k3_boundary_ops())return -168;
 if(k3_file_ops())return -169;
 if(k3_signal_entry_ops())return -170;
 return verify_components();
}
'''
    unit=source/'arch/k3/lib/k3-verify.c';unit.write_text(text)
    base=[arg for arg in report['kernel_objects'][0]['command'] if not str(arg).endswith('.o')]
    cmd=[*base,'arch/k3/lib/k3-verify.o'];run(cmd,'guest-kbuild')
    # This is a separate compile-only metadata check: llist runtime providers
    # are not yet linkable. Do not count this object as a runtime verifier.
    constants=source/'arch/k3/lib/k3-call-irq-constants.c'
    constants.write_text('#include <linux/smp_types.h>\n'
        '_Static_assert(IRQ_WORK_CLAIMED==4,"native claim flags");\n'
        '_Static_assert((IRQ_WORK_CLAIMED&IRQ_WORK_BUSY)==3,"native query");\n'
        '_Static_assert((CSD_TYPE_TTWU&CSD_FLAG_TYPE_MASK)==CSD_TYPE_TTWU,"native type field");\n'
        '_Static_assert((CSD_FLAG_LOCK&CSD_FLAG_TYPE_MASK)==0,"distinct flag fields");\n'
        '_Static_assert(sizeof(struct __call_single_node)==2,"native shared layout");\n')
    run([*base,'arch/k3/lib/k3-call-irq-constants.o'],'call-irq-constants-kbuild')
    bad_key=source/'arch/k3/lib/k3-bad-key.c'
    bad_key.write_text("""#include <linux/sched.h>
#include <linux/jump_label.h>
int bad_key(int *key) { return static_key_enabled(key); }
""")
    try:
        run([*base,'arch/k3/lib/k3-bad-key.o'],'reject-static-key')
    except ValueError as exc:
        if 'static assertion failed: invalid static key type' not in str(exc):
            raise
    else:
        raise ValueError('non-key pointer accepted by static_key_enabled')
    # Aggregate operations need a separate multi-cell protocol.
    bad=source/'arch/k3/lib/k3-bad-pcpu.c'
    bad.write_text("""#include <linux/percpu.h>
struct pair { unsigned long words[2]; };
static DEFINE_PER_CPU(struct pair, value);
struct pair read_pair(void) { return raw_cpu_read(value); }
""")
    try:
        run([*base,'arch/k3/lib/k3-bad-pcpu.o'],'reject-pcpu-aggregate')
    except ValueError as exc:
        if 'static assertion failed: per-CPU scalar requires one T27 cell' not in str(exc):
            raise
    else:
        raise ValueError('multi-cell per-CPU access accepted by scalar path')
    # Execute the actual stateless reporting bodies, isolated from unrelated
    # task_struct dependencies. This
    # component proof is explicitly not a full sched.h/type-layout build.
    sched=(source/'include/linux/sched.h').read_text()
    states=sched[sched.index('#ifdef __K3_NATIVE_T27__\n/* Used in tsk->__state: */'):sched.index('#define task_is_running')]
    reports=sched[sched.index('#ifdef __K3_NATIVE_T27__\n#define TASK_REPORT_IDLE'):sched.index('static inline unsigned int task_state_index')]
    chars=sched[sched.index('#ifdef __K3_NATIVE_T27__\nstatic const char k3_task_state_chars'):sched.index('static inline char task_state_to_char')]
    body='#include <asm/bitops.h>\n'+states+reports+chars
    body+='int k3_verify_task_reports(void){'
    for bit in range(16):
        expected=bit+1 if bit<7 else 2 if bit in (12,15) else 0
        body+=f'if(__task_state_index({3**bit}U,0)!={expected})return -1;'
    body+='if(__task_state_index(TASK_IDLE,0)!=8 || __task_state_index(TASK_FROZEN|TASK_IDLE,0)!=2)return -2;'
    for index,char in enumerate('RSDTtXZPI'):body+=f"if(task_index_to_char({index})!='{char}')return -3;"
    body+='return 42;}\n'
    (source/'arch/k3/lib/k3-task-reports.c').write_text(body)
    run([*base,'arch/k3/lib/k3-task-reports.o'],'task-reports-kbuild')
    if report['full_task_layout']['exit']:
        raise ValueError('canonical task_struct probe failed')
    (source/'arch/k3/lib/k3-task-runtime.c').write_text('''#define COMPILE_OFFSETS
#include <linux/sched.h>
static struct task_struct subject;
#ifndef CONFIG_THREAD_INFO_IN_TASK
static struct thread_info binding;
#endif
int k3_verify_task_runtime(void)
{
#ifndef CONFIG_THREAD_INFO_IN_TASK
    subject.stack=&binding;
#endif
    subject.dl.flags=19;
    k3_task_flags_set(&subject.flags,&PF_IDLE);
    k3_task_flags_set(&subject.flags,&PF_SUSPEND_TASK);
    if(subject.flags.words[0]!=3 || subject.flags.words[1]!=81)return -1;
    k3_task_flags_clear(&subject.flags,&PF_IDLE);
    if(subject.dl.flags!=19 || !k3_task_flags_test(&subject.flags,&PF_SUSPEND_TASK))return -2;
    subject.sched_remote_wakeup=1;
    subject.sched_task_hot=1;
    subject.sched_task_hot=0;
    if(!subject.sched_remote_wakeup)return -3;
    set_tsk_thread_flag(&subject,TIF_SIGPENDING);
    set_tsk_need_resched(&subject);
    if(!test_tsk_need_resched(&subject))return -4;
    clear_tsk_need_resched(&subject);
    if(test_tsk_need_resched(&subject) || !test_tsk_thread_flag(&subject,TIF_SIGPENDING))return -5;
    clear_tsk_thread_flag(&subject,TIF_SIGPENDING);
    return read_ti_thread_flags(task_thread_info(&subject))==0 ? 42 : -6;
}
''')
    run([*base,'arch/k3/lib/k3-task-runtime.o'],'task-runtime-kbuild')
    (source/'arch/k3/lib/k3-page-batch.c').write_text('''#include <asm/k3_encoded_page.h>
_Static_assert(sizeof(encoded_page_t)==2,"one full pointer plus flags");
int k3_verify_page_batch(void)
{
    encoded_page_t batch[3];
    unsigned long addr[5]={1,2,3812798742493UL,3812798742494UL,7625597484986UL};
    int i=0;
    while(i<5){
        struct page *ptr=(struct page *)addr[i];
        batch[0]=encode_page(ptr,ENCODED_PAGE_BIT_DELAY_RMAP|ENCODED_PAGE_BIT_NR_PAGES_NEXT);
        batch[1]=encode_nr_pages(addr[i]);
        batch[2]=encode_page(ptr,0);
        if(encoded_page_ptr(batch[0])!=ptr || encoded_page_flags(batch[0])!=4)return -1;
        if(encoded_page_flags(batch[1]) || encoded_nr_pages(batch[1])!=addr[i])return -2;
        if(encoded_page_ptr(batch[2])!=ptr || encoded_page_flags(batch[2]))return -3;
        i++;
    }
    return 42;
}
''')
    run([*base,'arch/k3/lib/k3-page-batch.o'],'page-batch-kbuild')
    (source/'arch/k3/lib/k3-mm-inherit.c').write_text('''#define COMPILE_OFFSETS
#include <linux/sched.h>
#include <linux/sched/coredump.h>
#include <linux/seqlock.h>
#include <linux/notifier.h>
#include <linux/mutex.h>
#include <asm/k3_mutex_owner.h>
#include <asm/k3_thread_limits.h>
#include <asm/mmu_context.h>
#include <k3/control.h>
static DEFINE_MUTEX(owner_test);
static struct mm_struct parent_mm, child_mm;
int k3_verify_context(void)
{
    if(k3_stack_budget(0) || k3_stack_budget(71) || k3_stack_budget(72)!=1 ||
       k3_stack_budget(144)!=2 || k3_stack_budget(ULONG_MAX)!=105911076180UL)return -36;
    parent_mm.def_flags=k3_vm_join(k3_vm_bit(0),k3_vm_bit(30));
    child_mm.def_flags=k3_vm_intersection(&parent_mm.def_flags,k3_vm_bit(30));
    if(!k3_vm_all(&child_mm.def_flags,k3_vm_bit(30)) ||
       k3_vm_any(&child_mm.def_flags,k3_vm_bit(0)))return -37;

    /* The earlier user-copy test already owns ASID 1. CREATE must fail
     * without adopting it. The next attempt must get a fresh space. */
    unsigned long saved_irq=arch_local_irq_save();
    if(init_new_context(NULL,&parent_mm)!=-ENOMEM || parent_mm.context.owner ||
       parent_mm.context.root.asid || !arch_irqs_disabled())return -38;
    if(init_new_context(NULL,&parent_mm) || parent_mm.context.root.asid!=2 ||
       init_new_context(NULL,&parent_mm)!=-EINVAL)return -39;
    child_mm.context=parent_mm.context;
    if(k3_mm_drop(&child_mm.context) || init_new_context(NULL,&child_mm) ||
       child_mm.context.root.asid!=3)return -40;
    int *user=(int *)59049;
    if(!k3t_map(2,59049,4782969,11) || !k3t_map(3,59049,4783698,11))return -41;
    int sent=731, received=0;
    k3_mm_bind(&parent_mm.context);
    if(raw_copy_to_user(user,&sent,1))return -42;
    arch_local_irq_enable();
    k3_mm_bind(&child_mm.context);
    sent=-819;
    if(raw_copy_to_user(user,&sent,1) || k3t_read(21)!=0)return -43;
    deactivate_mm(NULL,&parent_mm);
    if(raw_copy_from_user(&received,user,1) || received!=-819)return -44;
    deactivate_mm(NULL,&child_mm);
    deactivate_mm(NULL,NULL); /* first kernel_execve has no old mm */
    if(access_ok(user,1) || arch_irqs_disabled())return -45;
    k3_mm_bind(&parent_mm.context);
    destroy_context(&child_mm);
    if(raw_copy_from_user(&received,user,1) || received!=731)return -46;
    destroy_context(&parent_mm);
    if(access_ok(user,1) || k3_mm_drop(&parent_mm.context) ||
       k3t_map(2,59049,4782969,11) || arch_irqs_disabled())return -47;
    arch_local_irq_restore(saved_irq);
    return 42;
}
int k3_verify_mm_inherit(void)
{
    /* The negative endpoint and the unaligned next owner must survive
     * contention, CAS failure, handoff and pickup without pointer tags. */
    __k3_s54 lock_state = { 0 }, empty = { 0 };
    __k3_s54 mine = k3_mutex_pair((unsigned long)LONG_MIN, 0);
    if(!k3_mutex_acquire(&owner_test.owner,&lock_state,mine))return -30;
    k3_mutex_flags(&owner_test.owner,1,true);
    k3_mutex_flags(&owner_test.owner,3,true);
    if(k3_mutex_acquire(&owner_test.owner,&lock_state,mine))return -31;
    if(lock_state.low!=LONG_MIN || lock_state.high!=4)return -32;
    if(!k3_mutex_release(&owner_test.owner,&lock_state,k3_mutex_pair(5,10)))return -33;
    k3_mutex_flags(&owner_test.owner,9,false);
    lock_state=k3_atomic54_read(&owner_test.owner);
    if(lock_state.low!=5 || lock_state.high!=1)return -34;
    if(!k3_mutex_release(&owner_test.owner,&lock_state,empty))return -35;
    _Static_assert(sizeof(struct folio)==4*sizeof(struct page),"four page overlay");
    _Static_assert(sizeof(struct ptdesc)==sizeof(struct page),"descriptor size");
    if(k3_srcu_bank(0)!=0 || k3_srcu_bank(1)!=1 || k3_srcu_bank(2)!=1 || k3_srcu_bank(3)!=0)return -26;
    if(k3_srcu_advance(K3_SRCU_PERIOD-1)!=0 || k3_srcu_cookie(K3_SRCU_PERIOD-1)!=2)return -27;
    if(k3_srcu_cookie(K3_SRCU_PERIOD-2)!=0 || !k3_srcu_before(K3_SRCU_PERIOD-1,0))return -28;
    if(k3_srcu_before(0,K3_SRCU_PERIOD-1) || k3_srcu_distance(K3_SRCU_PERIOD-2,1)!=3)return -29;
    int errors[12]={1,2,3,7,8,9,80,81,728,729,2187,4095};
    int n=0;
    if(notifier_from_errno(0)!=NOTIFY_OK || notifier_from_errno(-1)!=NOTIFY_BAD)return -22;
    if(notifier_to_errno(NOTIFY_STOP) || notifier_to_errno(NOTIFY_DONE))return -23;
    while(n<12){
        int status=notifier_from_errno(-errors[n]);
        if((status&NOTIFY_STOP_MASK)!=NOTIFY_STOP_MASK || notifier_to_errno(status)!=-errors[n])return -24;
        if((status-NOTIFY_STOP_MASK)&NOTIFY_STOP_MASK)return -25;
        n++;
    }
    seqcount_t seq;
    seq.sequence=K3_SEQ_MODULUS-2U;
    unsigned start=raw_read_seqcount_begin(&seq);
    if(start!=K3_SEQ_MODULUS-2U)return -16;
    raw_write_seqcount_begin(&seq);
    unsigned seen;
    if(raw_seqcount_try_begin(&seq,seen) || seen!=K3_SEQ_MODULUS-1U)return -17;
    if(raw_seqcount_begin(&seq)!=start)return -18;
    raw_write_seqcount_end(&seq);
    if(seq.sequence || !read_seqcount_retry(&seq,start))return -19;
    if(!raw_seqcount_try_begin(&seq,seen) || read_seqcount_retry(&seq,seen))return -20;
    seq.sequence=K3_SEQ_MODULUS-2U;
    write_seqcount_invalidate(&seq);
    if(seq.sequence)return -21;
    struct folio f;
    f._mm_ids=FOLIO_MM_IDS_SHARED_BIT;
    f._mm_id[0]=MM_ID_MAX;
    f._mm_id[1]=1;
    if(f._mm_ids!=3 || f._mm_id[0]!=MM_ID_MAX)return -7;
    __k3_s54 initial={3812798742493L,0}, one={1,0}, next={-3812798742493L,1};
    struct percpu_counter *counter=&child_mm.rss_stat[0];
    unsigned long irq=arch_local_irq_save();
    if(percpu_counter_init(counter,initial,0))return -8;
    if(percpu_counter_limited_add(counter,initial,one))return -9;
    percpu_counter_inc(counter);
    if(percpu_counter_compare(counter,next))return -10;
    percpu_counter_dec(counter);
    if(percpu_counter_compare(counter,initial))return -11;
    k3_atomic54_set(&parent_mm.pinned_vm,initial);
    __k3_s54 observed={0,0};
    if(k3_atomic54_try_cmpxchg(&parent_mm.pinned_vm,&observed,next))return -12;
    if(k3_s54_compare(&observed,&initial))return -13;
    if(!k3_atomic54_try_cmpxchg(&parent_mm.pinned_vm,&observed,next))return -14;
    observed=k3_atomic54_read(&parent_mm.pinned_vm);
    if(k3_s54_compare(&observed,&next) || !arch_irqs_disabled())return -15;
    arch_local_irq_restore(irq);
    unsigned long *src=ACCESS_PRIVATE(&parent_mm.flags,__mm_flags);
    const unsigned long *dst=__mm_flags_get_bitmap(&child_mm);
    unsigned int i=0;
    while(i<512){
        unsigned long filter=k3_dump_filter_from_number(i);
        if(k3_dump_filter_to_number(filter)!=i)return -1;
        if(filter!=(filter & MMF_DUMP_FILTER_MASK))return -2;
        i++;
    }
    src[0]=MMF_DUMP_FILTER_MASK | BIT(MMF_UNSTABLE) | MMF_DISABLE_THP_MASK;
    src[1]=K3_MMF_HIGH | K3_MMF_HIGH_BIT(MMF_HAS_PINNED);
    __mm_flags_set_mask_dumpable(&parent_mm,SUID_DUMP_ROOT);
    k3_mmf_inherit(&child_mm,&parent_mm);
    if(get_dumpable(&child_mm)!=SUID_DUMP_ROOT || dst[1]!=K3_MMF_HIGH)return -3;
    if(dst[0]!=(BIT(1)|MMF_DUMP_FILTER_MASK|MMF_DISABLE_THP_MASK))return -4;
    src[1]|=K3_MMF_HIGH_BIT(MMF_HAS_MDWE_NO_INHERIT);
    __mm_flags_set_mask_dumpable(&parent_mm,SUID_DUMP_USER);
    k3_mmf_inherit(&child_mm,&parent_mm);
    if(get_dumpable(&child_mm)!=SUID_DUMP_USER || dst[2])return -5;
    if(dst[1]!=(K3_MMF_HIGH_BIT(MMF_TOPDOWN)|K3_MMF_HIGH_BIT(MMF_VM_MERGE_ANY)))return -6;
    return 42;
}
''')
    run([*base,'arch/k3/lib/k3-mm-inherit.o'],'mm-inherit-kbuild')
    # Keep real imports unresolved until Linux supplies the boot task,
    # stack and start_kernel. Only the binding operation runs in the guest.
    sys.path.insert(0,str(ROOT/'tools'))
    from k3ld import read_object, initial_stack
    config=set((out/'.config').read_text().splitlines())
    # A disabled provider must not be needed to relocate the enabled paths.
    optional={
        'kernel/sys.o': [('POSIX_TIMERS','fn_update_rlimit_cpu')],
        'kernel/sched/fair.o': [('ENERGY_MODEL CPU_FREQ_GOV_SCHEDUTIL','fn_sugov_effective_cpu_perf')],
        'kernel/irq/chip.o': [('SMP','fn_irq_do_set_affinity')],
        'mm/swap.o': [('HUGETLB_PAGE','fn_free_huge_folio'),('ZONE_DEVICE','fn_free_zone_device_folio'),
                      ('TRANSPARENT_HUGEPAGE','fn___folio_unqueue_deferred_split')],
        'mm/vmscan.o': [('SHMEM','fn_shmem_writeout'),('TRANSPARENT_HUGEPAGE','fn___folio_unqueue_deferred_split')],
        'mm/truncate.o': [('FS_DAX','fn_dax_delete_mapping_entry'),('FS_DAX','fn_dax_invalidate_mapping_entry_sync')],
        'mm/mm_init.o': [('CMA','fn_cma_declare_contiguous_nid')],
        'mm/show_mem.o': [('CMA','fn_cma_declare_contiguous_nid')],
    }
    def check_optional(path,obj):
        for features,symbol in optional.get(path,()):
            if all('CONFIG_'+flag+'=y' in config for flag in features.split()):
                continue
            if any(r['symbol']==symbol for r in obj['relocations']):
                raise ValueError(path+' unexpectedly requires '+symbol)
    def build_unit(directory,unit):
        path=directory+'/'+unit+'.o'
        cmd=[('obj='+directory if arg.startswith('obj=') else arg) for arg in base]
        run([*cmd,path],(directory.replace('/','-')+'-' if unit in ('extable','inode') else '')+unit+'-kbuild')
        obj=read_object(out/path)
        check_optional(path,obj)
        return obj
    def requires(obj,names):
        refs={r['symbol'] for r in obj['relocations']}-{s['name'] for s in obj['symbols']}
        if not names<=refs:raise ValueError('missing kernel imports: '+repr(names-refs))
    ni=build_unit('kernel','sys_ni')
    aliases=set(ni.get('weak',()))
    entries={s['name']:s['offset'] for s in ni['symbols'] if s['global']}
    if (not {'fn_sys_io_setup','fn_compat_sys_io_setup'} <= aliases or
        'fn_sys_ni_syscall' not in entries or 'fn_sys_ni_syscall' in aliases or
        any(not name.startswith(('fn_sys_', 'fn_compat_sys_')) or
            entries.get(name)!=entries['fn_sys_ni_syscall'] for name in aliases)):
        raise ValueError('conditional syscalls must alias the real native ENOSYS provider')
    restart=build_unit('kernel','restart_syscall')
    requires(restart,{'fn_current_thread_info'})
    if not {'fn_sys_restart_syscall','fn_do_no_restart_syscall'}<={s['name'] for s in restart['symbols'] if s['global']}:
        raise ValueError('missing restart block entry points')
    traps=build_unit('arch/k3/kernel','traps')
    requires(traps,{'fn__printk','fn_panic'})
    build_unit('arch/k3/kernel','entry')
    irq=build_unit('arch/k3/kernel','irq')
    dummy=build_unit('kernel/irq','dummychip')
    if not {'g_dummy_irq_chip','g_no_irq_chip'}<={item['name'] for item in dummy['symbols'] if item['global']}:raise ValueError('missing IRQ chip definitions')
    requires(dummy,{'fn__printk','fn_ack_bad_irq','fn____ratelimit'})
    chip=build_unit('kernel/irq','chip')
    desc=build_unit('kernel/irq','irqdesc')
    requires(chip,{'fn___irq_get_desc_lock','fn___irq_put_desc_unlock','fn_handle_irq_event'})
    requires(desc,{'fn_irq_modify_status','fn_handle_bad_irq','fn_arch_early_irq_init'})
    for obj,expected in [(chip,{'fn_irq_set_chip','fn_irq_set_irq_type','fn_irq_modify_status'}),
                         (desc,{'fn_generic_handle_irq','fn_irq_to_desc','fn_early_irq_init'})]:
        missing=expected-{item['name'] for item in obj['symbols'] if item['global']}
        if missing:raise ValueError('missing generic IRQ providers: '+repr(missing))
    if 'CONFIG_LOG_BUF_SHIFT=12' in (out/'.config').read_text().splitlines():
        archive=run(['ar','t','init/built-in.a'],'init-archive')
        members=archive.stdout.splitlines()
        required={'init/main.o','init/calibrate.o','init/version.o','init/do_mounts.o','init/init_task.o'}
        if not required<=set(members) or 'init/version-timestamp.o' in members:
            raise ValueError('wrong archive members for the preliminary kernel link')
        main_obj=build_unit('init','main')
        check_kernel_entry(main_obj)
        seed=next(s for s in main_obj['symbols'] if s['name']=='g_loops_per_jiffy')
        if main_obj['words'][seed['offset']]!=4096:
            raise ValueError('wrong initial calibration scale')
        requires(main_obj,{'fn_calibrate_delay'})
        if 'CONFIG_STRICT_KERNEL_RWX=y' not in (out/'.config').read_text().splitlines():
            inactive={'fn_mark_rodata_ro','fn_ptdump_check_wx','g_rodata_enabled'}
            if inactive & {r['symbol'] for r in main_obj['relocations']}:
                raise ValueError('inactive strict RWX path retained a kernel dependency')
        check_arch_entry(build_unit('arch/k3/kernel','sched'),
                         build_unit('arch/k3/kernel','setup'),irq)
        version=build_unit('init','version')
        if not {'g_init_uts_ns','g_linux_banner'}<=set(version.get('weak',())):
            raise ValueError('missing preliminary weak UTS data')
        if not any(sec['name']=='.k3.linux.notes' for sec in version['sections']):
            raise ValueError('missing kernel build salt and LTO metadata')
        stamp=build_unit('init','version-timestamp')
        if {'g_init_uts_ns','g_linux_banner'} & set(stamp.get('weak',())):
            raise ValueError('weak final timestamp data')
        requires(stamp,{'g_init_user_ns'})
        check_version_timestamp(stamp,out)
        requires(build_unit('kernel','signal'),{'fn_k3_signal_user_sp','fn_schedule_hrtimeout_range'})
        build_unit('kernel/time','sleep_timeout')
        panic=build_unit('kernel','panic')
        softirq=build_unit('kernel','softirq')
        opened=build_unit('fs','open')
        requires(opened,{'fn_build_open_flags','fn_build_open_how','fn_k3_s54_combine',
                         'fn_k3_task_flags_test','fn_fd_install'})
        if not {'fn_sys_openat2','fn_vfs_fallocate','fn_do_truncate','fn_vfs_open'} <= {
                s['name'] for s in opened['symbols'] if s['global']}:
            raise ValueError('missing open and range providers')
        scalar=build_unit('fs','rw_scalar')
        requires(scalar,{'fn_fdget_pos','fn_fput','fn_access_ok','fn_iov_iter_kvec','fn_k3_s54_combine'})
        if not {'fn_sys_read','fn_sys_write','fn_vfs_read','fn_vfs_write','fn_rw_verify_area',
                'fn_kernel_read','fn_kernel_write'}<={s['name'] for s in scalar['symbols'] if s['global']}:
            raise ValueError('missing scalar I/O providers')
        exit_unit=build_unit('kernel','exit')
        requires(exit_unit,{'fn_do_task_dead','fn_k3_u54_add','fn_k3_task_flags_set','fn_k3_uaccess_set_asid'})
        if not {'fn_sys_exit','fn_sys_exit_group','fn_do_exit','fn_kernel_wait4','fn_sys_waitid'}<={s['name'] for s in exit_unit['symbols'] if s['global']}:
            raise ValueError('missing exit and wait providers')
        cache=build_unit('mm','filemap')
        requires(cache,{'fn_k3_s54_compare','fn_k3_u54_div_word','fn_errseq_check_and_advance','fn_errseq_set'})
        errors=build_unit('lib','errseq')
        requires(errors,{'fn_arch_local_irq_save','fn_arch_local_irq_restore','fn_warn_slowpath_fmt'})
        if not {'fn_errseq_check_and_advance','fn_errseq_set','fn_errseq_sample','fn_errseq_check'}<={s['name'] for s in errors['symbols'] if s['global']}:
            raise ValueError('missing writeback error providers')
        file_unit=build_unit('fs','file')
        requires(file_unit,{'fn_fput_close','fn_fput_close_sync'})
        if not {'fn_sys_close','fn_filp_close'}<={s['name'] for s in file_unit['symbols'] if s['global']}:
            raise ValueError('missing file close providers')
        user=build_unit('kernel','user')
        if not {'g_root_user','g_init_user_ns','fn_find_user','fn_free_uid','fn_alloc_uid'}<={s['name'] for s in user['symbols'] if s['global']}:
            raise ValueError('missing initial user namespace or UID providers')
        # Three identity maps, each with five extent slots and a count.
        # UINT_MAX has balanced cell representation -1. UID -1 is excluded.
        pos=next(s['offset'] for s in user['symbols'] if s['name']=='g_init_user_ns')
        if user['words'][pos:pos+48]!=([0,0,-1]+[0]*12+[1])*3:
            raise ValueError('invalid initial UID, GID or project mapping')
        ctl=build_unit('kernel','sysctl')
        pos=next(s['offset'] for s in ctl['symbols'] if s['name']=='g_sysctl_long_vals' and s['global'])
        if ctl['words'][pos:pos+3]!=[0,1,M]:
            raise ValueError('incorrect sysctl long range')
        caps=build_unit('kernel','capability')
        requires(caps,{'fn_bitmap_from_arr32','fn_bitmap_to_arr32','fn_commit_creds','fn_k3_wire_get','fn_k3_task_flags_set'})
        if not {'fn_sys_capget','fn_sys_capset','fn_ns_capable'}<={s['name'] for s in caps['symbols'] if s['global']}:
            raise ValueError('missing upstream capability operations')
        resource=build_unit('kernel','resource')
        requires(resource,{'fn_k3_task_flags_copy','fn_k3_task_flags_set','fn_k3_pfn_up'})
        if not {'g_iomem_resource','g_ioport_resource','fn_request_resource','fn_walk_system_ram_range','fn_iomem_is_exclusive'}<={s['name'] for s in resource['symbols'] if s['global']}:
            raise ValueError('missing resource tree providers')
        oom=build_unit('mm','oom_kill')
        requires(oom,{'fn_k3_task_flags_test','fn_k3_atomic_dec_and_test'})
        for name in ('fn_k3_rss_pages','fn_k3_pages_to_kib'):
            if not any(s['name']==name and not s['global'] for s in oom['symbols']) or not local_call(oom,name):
                raise ValueError('missing local OOM accounting call: '+name)
        if not {'fn_oom_badness','fn_out_of_memory','fn_exit_oom_victim'}<={s['name'] for s in oom['symbols'] if s['global']}:
            raise ValueError('missing OOM providers')
        advice=build_unit('mm','fadvise')
        requires(advice,{'fn___filemap_fdatawrite_range','fn_force_page_cache_ra','fn_invalidate_mapping_pages','fn_k3_s54_combine'})
        if not {'fn_generic_fadvise','fn_vfs_fadvise'}<={s['name'] for s in advice['symbols'] if s['global']}:
            raise ValueError('missing page-cache advice providers')
        parser=build_unit('lib','parser')
        requires(parser,{'fn_kstrtou64','fn_simple_strtoul'})
        if not {'fn_match_token','fn_match_u64'}<={s['name'] for s in parser['symbols'] if s['global']}:
            raise ValueError('missing option parser')
        cpu=build_unit('kernel','cpu')
        requires(cpu,{'fn_match_token','fn_test_and_set_bit','fn_k3_atomic_inc'})
        if not {'fn_boot_cpu_init','fn_boot_cpu_hotplug_init','fn_set_cpu_online','g___cpu_online_mask'}<={s['name'] for s in cpu['symbols'] if s['global']}:
            raise ValueError('missing boot CPU providers')
        fork=build_unit('kernel','fork')
        requires(fork,{'fn_k3_mm_create','fn_k3_mm_drop','fn_k3_mm_detach','fn_k3_mm_bind','fn_sched_fork'})
        if not {'fn_mm_alloc','fn_copy_process','fn_kernel_clone','fn_kernel_thread','fn_user_mode_thread','fn_fork_init'}<={s['name'] for s in fork['symbols'] if s['global']}:
            raise ValueError('missing upstream process creation providers')
        mutex=build_unit('kernel/locking','mutex')
        requires(mutex,{'fn_k3_flags_word_clear','fn_schedule_preempt_disabled'})
        if not {'fn_mutex_lock','fn_mutex_unlock','fn_mutex_trylock','fn_mutex_is_locked'}<={s['name'] for s in mutex['symbols'] if s['global']}:
            raise ValueError('missing upstream mutex providers')
        lifetime=build_unit('fs','file_table')
        requires(lifetime,{'fn___file_ref_put','fn_k3_u54_muldiv','fn_k3_task_flags_test','fn_k3_s54_combine'})
        if not {'fn_fput','fn_fput_close','fn_fput_close_sync','fn_files_init','fn_files_maxfiles_init'}<={s['name'] for s in lifetime['symbols'] if s['global']}:
            raise ValueError('missing file lifetime providers')
        requires(file_unit,{'fn_bitmap_copy_and_extend','fn_find_next_zero_bit','fn_call_rcu','fn_fput'})
        if not {'g_init_files','fn_fdget','fn_fdget_pos','fn_fdget_raw','fn_dup_fd'}<={s['name'] for s in file_unit['symbols'] if s['global']}:
            raise ValueError('missing descriptor table providers')
        fs_struct=build_unit('fs','fs_struct')
        cred_unit=build_unit('kernel','cred')
        requires(cred_unit,{'fn_bitmap_from_arr64','fn_test_bit','fn_k3_wire_put'})
        pid_unit=build_unit('kernel','pid')
        if not {'fn_sys_getpid','fn_sys_gettid','fn_sys_getppid'}<={s['name'] for s in pid_unit['symbols'] if s['global']}:
            raise ValueError('missing process identity providers')
        pool=build_unit('mm','mempool')
        requires(softirq,{'g_irq_stat'})
        requires(pid_unit,{'fn_fdget','fn_fput','fn_pidfd_pid','fn_ptrace_may_access'})
        requires(pool,{'fn_k3_flags_word_clear','fn_prepare_to_wait','fn_io_schedule_timeout'})
        strings=build_unit('lib','string')
        rate=build_unit('lib','ratelimit')
        regs=build_unit('lib','irq_regs')
        requires(strings,{'g__ctype'})
        requires(rate,{'fn_k3_flags_word_clear','fn__printk_deferred'})
        for obj,names in [(panic,{'fn_panic'}),
                          (strings,{'fn_sized_strscpy','fn_strcmp','fn_memcmp'}),
                          (rate,{'fn____ratelimit'}),(regs,{'g___irq_regs'}),
                          (cred_unit,{'g_init_cred','fn_copy_creds','fn_prepare_creds','fn_commit_creds'}),
                          (pid_unit,{'g_init_struct_pid','g_init_pid_ns','fn_pid_idr_init','fn_pidfd_get_pid'}),
                          (pool,{'fn_mempool_init_node','fn_mempool_alloc_noprof'}),
                          (softirq,{'fn_raise_softirq_irqoff','fn___do_softirq'}),
                          (fs_struct,{'g_init_fs','fn_copy_fs_struct','fn_chroot_fs_refs'})]:
            if not names<={s['name'] for s in obj['symbols'] if s['global']}:
                raise ValueError('missing native providers '+repr(names))
        for obj in (panic,softirq):
            requires(obj,{'fn__printk'})
        irq_text=next(sec for sec in softirq['sections'] if sec['name']=='.softirqentry.text')
        soft_entry=next(s for s in softirq['symbols'] if s['name']=='fn___do_softirq')
        if not irq_text['offset']<=soft_entry['offset']<irq_text['offset']+irq_text['size']:
            raise ValueError('softirq entry outside its dedicated text section')
        mounts=build_unit('init','do_mounts')
        requires(mounts,{'fn_ramfs_init_fs_context','fn_ktime_get_raw',
                         'fn_k3_ktime_add_safe','fn_k3_s54_compare'})
        expected={'fn_prepare_namespace','fn_init_rootfs','g_rootfs_fs_type'}
        if not expected<={s['name'] for s in mounts['symbols'] if s['global']}:
            raise ValueError('missing root namespace providers')
        log=build_unit('kernel/printk','printk')
        for obj in (chip,desc,softirq,log):
            if any(r['symbol']=='fn___bad_size_call_parameter' for r in obj['relocations']):
                raise ValueError('unresolved per-CPU size dispatch in native scalar operations')
        nbcon=build_unit('kernel/printk','nbcon')
        for obj,expected in [(log,{'fn__printk','fn_vprintk_store','fn_console_init'}),
                             (nbcon,{'fn_nbcon_seq_read','fn_nbcon_seq_force'})]:
            missing=expected-{item['name'] for item in obj['symbols'] if item['global']}
            if missing:raise ValueError('missing printk providers: '+repr(missing))
        sections={s['name']:s['size'] for s in log['sections']}
        for name in ('__param','.init.setup','.initcall4.init','.initcall7.init','.sched.text'):
            if not sections.get(name):raise ValueError('missing printk section '+name)
        requires(log,{'fn_nbcon_seq_read','fn_prb_read_valid','fn_vsnprintf'})
    requires(irq,{'fn_k3_install_irq','fn_generic_handle_irq','fn_irq_enter','fn_irq_exit',
                  'fn_irq_set_chip','fn___irq_set_handler','fn_handle_simple_irq'})
    signal=build_unit('arch/k3/kernel','signal')
    requires(signal,{'fn_k3t_copy_to_user','fn_k3t_copy_from_user'})
    head=build_unit('arch/k3/kernel','head')
    if not any(s['name']=='start' and s['global'] and not s['offset'] for s in head['symbols']):
        raise ValueError('missing boot entry')
    requires(head,{'g_init_stack','fn_k3_boot_start','kernel_trap_entry'})
    if not any(r['symbol']=='g_init_stack' and r['type']=='ABS27' and r['addend']==offsets['K3_STACK_WORDS'] for r in head['relocations']):
        raise ValueError('entry must use the full initial stack')
    task=build_unit('init','init_task')
    stack=initial_stack(task)
    if not stack or stack['size']!=4 or not any(
            r['offset']==stack['offset'] and r['symbol']=='g_init_task'
            and r['type']=='WRAP27' and r['addend']==0 for r in task['relocations']):
        raise ValueError('initial thread_info does not reference the upstream boot task')
    requires(task,{'g_init_stack','g_init_mm','g_init_fs','g_init_cred','g_init_struct_pid'})
    mm=build_unit('mm','init-mm')
    requires(mm,{'g_init_user_ns'})
    if not {'g_init_mm','fn_setup_initial_init_mm','g_vma_dummy_vm_ops'} <= {
            sym['name'] for sym in mm['symbols'] if sym['global']}:
        raise ValueError('missing upstream initial address space definitions')
    clock=build_unit('kernel/sched','clock')
    requires(clock,{'g_jiffies','g_static_key_initialized','fn_warn_slowpath_fmt'})
    if not {'fn_sched_clock_init','fn_sched_clock_cpu','fn_update_rq_clock'} <= {
            sym['name'] for sym in clock['symbols'] if sym['global']}:
        raise ValueError('missing scheduler clock providers')
    idle=build_unit('kernel/sched','idle')
    requires(idle,{'fn_schedule_idle','g_runqueues','fn_k3_task_flags_set',
                   'g___cpuidle_text_start','g___cpuidle_text_end'})
    entries={sym['name']:sym['offset'] for sym in idle['symbols'] if sym['global']}
    if 'fn_cpu_startup_entry' not in entries or not any(
            sec['name']=='.cpuidle.text' and sec['offset'] <=
            entries.get('fn_default_idle_call',-1) < sec['offset']+sec['size']
            for sec in idle['sections']):
        raise ValueError('missing idle startup entry or misplaced default_idle_call')
    dispatch=build_unit('arch/k3/kernel','sys_k3')
    requires(dispatch,{'fn_sys_exit','fn_sys_read','fn_sys_write','fn_sys_getpid',
                       'fn_sys_sched_yield','fn_sys_restart_syscall'})
    boot=build_unit('arch/k3/kernel','sched')
    requires(boot,{'fn_start_kernel','fn_k3_boot_bind_task','g_init_task','g_init_thread_info','g_init_stack'})
    build_unit('arch/k3/kernel','process')
    machine=build_unit('arch/k3/kernel','machine')
    requires(machine,{'fn_arch_local_irq_disable','fn_k3_iowrite_word','fn_do_kernel_restart','fn_do_kernel_power_off'})
    ring=build_unit('kernel/printk','printk_ringbuffer')
    if not {'fn_prb_reserve','fn_prb_commit','fn_prb_read_valid'}.issubset(
            {s['name'] for s in ring['symbols'] if s['global']}):
        raise ValueError('incomplete upstream printk ring buffer')
    build_unit('kernel','range')
    build_unit('lib','cmdline')
    if 'CONFIG_BLK_DEV_INITRD=y' not in (out/'.config').read_text().splitlines():
        root=build_unit('init','noinitramfs')
        requires(root,{'fn_init_mkdir','fn_init_mknod','fn__printk','fn___usermodehelper_set_disable_depth'})
        section=next(x for x in root['sections'] if x['name']=='.initcallrootfs.init')
        if section['size']!=1 or not any(r['symbol']=='fn_default_rootfs' and r['offset']==section['offset']
                and not r['addend'] and r['type']=='WRAP27' for r in root['relocations']):
            raise ValueError('missing rootfs initcall relocation')
    if 'CONFIG_UTS_NS=y' in (out/'.config').read_text().splitlines():
        # The external provider needs the real allocator and namespace tree.
        # Check the import separately from the runnable selector tests.
        (source/'arch/k3/lib/k3-uts-import.c').write_text("""#include <linux/sched.h>
#include <linux/utsname.h>
struct uts_namespace *k3_uts_import(u64, struct user_namespace *, struct uts_namespace *);
struct uts_namespace *k3_uts_import(u64 flags, struct user_namespace *user, struct uts_namespace *old)
{
    return copy_utsname(flags, user, old);
}
""")
        requires(build_unit('arch/k3/lib','k3-uts-import'),{'fn_copy_utsname'})
    requires(build_unit('kernel','nstree'),{'fn_rb_insert_color','fn_rb_erase','fn_rb_prev'})
    build_unit('lib','rbtree')
    if 'CONFIG_LOG_BUF_SHIFT=12' in (out/'.config').read_text().splitlines():
        requires(build_unit('kernel','nsproxy'),{'fn_fdget','fn_fput','fn_copy_mnt_ns','fn_bitmap_from_arr64'})
        build_unit('kernel','nscommon')
    copy=build_unit('lib','usercopy')
    requires(copy,{'fn_raw_copy_from_user','fn_raw_copy_to_user','fn_access_ok'})
    checks=[out/'lib/usercopy.o',out/'kernel/nstree.o',out/'lib/rbtree.o',out/'kernel/restart_syscall.o',out/'arch/k3/kernel/signal.o',out/'arch/k3/kernel/process.o',out/'lib/cmdline.o']
    for unit in ('signal','cap','vtime','xarray','dev','work','address','rate','clock','radix','uevent','boot-task','range','debug','mount','namespace','ring','clone','hrtimer','vma','section','signal-time','ioport','ioprio','slab','wakeup','boundary','file','signal-entry'):
        name='k3-'+unit+'-ops'
        (source/'arch/k3/lib'/(name+'.c')).write_bytes((ROOT/'tests/linux'/(name+'.c')).read_bytes())
        obj='arch/k3/lib/'+name+'.o'
        run([*base,obj],name+'-kbuild')
        checks.append(out/obj)
    rq=source/'arch/k3/lib/k3-rq.c'
    rq.write_text('''#define COMPILE_OFFSETS
#include <linux/kbuild.h>
#include <linux/types.h>
#include "../../../kernel/sched/sched.h"
#include <generated/rq-offsets.h>
_Static_assert(sizeof(((struct rq *)0)->clock)==2,"native runqueue clock");
_Static_assert(sizeof(((struct rq *)0)->cfs.sum_w_vruntime)==2,"signed virtual time");
_Static_assert(sizeof(((struct rq *)0)->rt.active.bitmap)==4,"RT priorities and delimiter");
_Static_assert(offsetof(struct rq, nr_pinned)==RQ_nr_pinned,"generated runqueue offset");
int k3_verify_rq(void);
int k3_verify_rq(void)
{
    static struct rq queue;
    unsigned int *pinned=(unsigned int *)((void *)&queue+RQ_nr_pinned);
    queue.push_busy=17;
    queue.nr_pinned=41;
    if (*pinned!=41) return -1;
    *pinned=42;
    if (queue.push_busy!=17) return -2;
    return queue.nr_pinned;
}
''')
    run([*base,'arch/k3/lib/k3-rq.o'],'rq-layout-kbuild')
    entry=work/'guest-entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
    asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));vm=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
    start=work/'guest-entry.o';run([asm,'-r',entry,'-o',start],'guest-entry')
    objects=checks+[out/'arch/k3/lib/k3-rq.o',out/'arch/k3/lib/k3-verify.o',out/'arch/k3/lib/k3-task-reports.o',out/'arch/k3/lib/k3-task-runtime.o',out/'arch/k3/lib/k3-page-batch.o',out/'arch/k3/lib/k3-mm-inherit.o']+[Path(obj['path']) for stage in report['kernel_objects'] for obj in stage['objects']]
    # Exercise counted output separately so raw UART octets cannot corrupt
    # the text log or be mistaken for an upstream kernel boot.
    (source/'arch/k3/lib/k3-uart.c').write_bytes((ROOT/'tests/linux/k3-uart.c').read_bytes())
    run([*base,'arch/k3/lib/k3-uart.o'],'uart-kbuild')
    uart_objects=[out/'arch/k3/lib/k3-uart.o']+[Path(o['path']) for stage in report['kernel_objects'] for o in stage['objects']]
    # Exercise the actual Kbuild vector and ERET. Check the discarded
    # mode slot before the next push, independently of the C frame fixture.
    trap_source=work/'trap-entry.s'
    trap_source.write_text('''.global _start
.extern kernel_trap_entry
_start:
li r7,#2000000
li r0,kernel_trap_entry
setvec r0
li r0,#42
li r1,#11
li r2,#12
li r3,#13
li r4,#14
li r5,#15
li r6,#16
trap #3
subi r5,#15
brnz r5,bad_frame
subi r7,#1
load r5,[r7]
addi r7,#1
halt
bad_frame:
li r0,#-1
halt
''')
    trap_start=work/'trap-entry.o'
    run([asm,'-r',trap_source,'-o',trap_start],'trap-entry')
    check_unrelated_store(work,out,asm,vm,read_object(out/'arch/k3/kernel/entry.o'))
    # The observer exercises actual hardware delivery through entry.o.
    # Generic Linux IRQ routing is separately checked at the import boundary.
    irq_source=work/'irq-entry.s'
    irq_source.write_text(""".global _start
.extern kernel_trap_entry
.extern fn_k3_irq_ops
_start:
li r7,#2000000
li r0,kernel_trap_entry
setvec r0
call fn_k3_irq_ops
halt
""")
    native=[Path(o['path']) for stage in report['kernel_objects'] for o in stage['objects']]
    extra=[]
    user_entry=work/'user-entry.o'
    run([asm,'-r',ROOT/'tests/linux/k3-user-entry.s','-o',user_entry],'user-entry')
    extra.append(('k3-user-entry',[user_entry,out/'arch/k3/kernel/entry.o'],2000000))
    pcpu_source=(source/'mm/percpu.c').read_text()
    slot_shift=next(line for line in pcpu_source.splitlines() if line.startswith('#define PCPU_SLOT_BASE_SHIFT'))
    slot_start=pcpu_source.index('static int __pcpu_size_to_slot(int size)')
    slot_body=pcpu_source[slot_start:pcpu_source.index('\n}',slot_start)+2]
    fixture=(ROOT/'tests/linux/k3-libmath.c').read_text().replace(
        '/* upstream slot function */',slot_shift+'\n'+slot_body)
    (source/'arch/k3/lib/k3-libmath.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-libmath')
    extra.append(('k3-libmath',[start,out/'arch/k3/lib/k3-libmath.o',out/'lib/math/gcd.o',
                               out/'lib/math/lcm.o',out/'lib/math/div64.o',*native],2000000))
    cs=(source/'kernel/time/clocksource.c').read_text()
    jiff=(source/'kernel/time/jiffies.c').read_text()
    i=cs.index('clock_cycle_t clocks_calc_max_nsecs(')
    j=jiff.index('static inline clock_cycle_t k3_tick_sum(')
    bounds=cs[i:cs.index('\n}',i)+2]+'\n'+jiff[j:jiff.index('\n}',j)+2]
    fixture=(ROOT/'tests/linux/k3-clocksource.c').read_text().replace('/* upstream clock bounds */',bounds)
    checks=[]
    radix=3**27
    for width,mult,shift in ((9,17,2),(27,65610000000,8),(38,radix-1,26),(54,1234567,13)):
        top=3**width-1
        limit=top//2+top//4+top//8
        adj=mult*11//100
        bound=min(top,(radix**2-1)//(mult+adj))
        ns=bound*(mult-adj)//3**shift//2
        checks.append(f'mask=(clock_cycle_t){{{top%radix}UL,{top//radix}UL}};')
        checks.append('if(!k3_clock_span(mask)) return 4; limit=k3_raw_limit(mask);')
        checks.append(f'if(limit.low!={limit%radix}UL || limit.high!={limit//radix}UL) return 5;')
        checks.append('before=mask;now=(clock_cycle_t){1,0};result=clocksource_delta(now,before,mask,limit);')
        checks.append('if(result.low!=2 || result.high) return 6;')
        checks.append('result=clocksource_delta(before,now,mask,limit); if(result.low || result.high) return 7;')
        checks.append(f'result=clocks_calc_max_nsecs({mult}UL,{shift},{adj}UL,mask,&bound);')
        checks.append(f'if(bound.low!={bound%radix}UL || bound.high!={bound//radix}UL) return 8;')
        checks.append(f'if(result.low!={ns%radix}UL || result.high!={ns//radix}UL) return 9;')
    fixture=fixture.replace('/* clocksource oracle */','\n'.join(checks))
    (source/'arch/k3/lib/k3-clocksource.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-clocksource')
    extra.append(('k3-clocksource',[start,out/'arch/k3/lib/k3-clocksource.o',*native],2000000))
    tk=(source/'kernel/time/timekeeping.c').read_text()
    begin=tk.index('static inline clock_cycle_t timekeeping_cycles_to_ns(')
    convert=tk[begin:tk.index('\n}',begin)+2]
    fixture=(ROOT/'tests/linux/k3-time-read.c').read_text().replace('/* upstream timekeeping_cycles_to_ns */',convert)
    checks=[]
    radix=3**27
    def limbs(value):
        return f'(clock_cycle_t){{{value%radix}UL,{value//radix}UL}}'
    for idx,(width,last,now,limit,mult,shift,frac) in enumerate((
            (9,19681,1,5,17,2,8),(9,2,1,5,7,2,17),
            (9,0,9841,20,9,1,8),(9,0,9842,20,9,1,8),
            (27,1,0,radix-1,4,1,6),(38,radix-1,radix+7,2,radix-1,8,radix+1),
            (54,0,radix**2//2,radix,radix-1,26,radix**2-1),
            (54,0,radix**2//2,radix,radix-1,0,radix**2-1),
            (54,radix**2-1,0,1,1,27,radix-1))):
        span=3**width
        delta=(now-last)%span
        if delta>limit and delta>span//2:
            delta=0
        ns=((delta*mult+frac)//3**shift)%(radix**2)
        checks.append(f'base.mask={limbs(span-1)};base.cycle_last={limbs(last)};')
        checks.append(f'counter.max_cycles={limbs(limit)};base.mult={mult}UL;base.shift={shift};')
        checks.append(f'base.xtime_nsec={limbs(frac)};result=timekeeping_cycles_to_ns(&base,{limbs(now)});')
        checks.append(f'if(result.low!={ns%radix}UL || result.high!={ns//radix}UL) return {idx+1};')
    (source/'arch/k3/lib/k3-time-read.c').write_text(fixture.replace('/* timekeeping oracle */','\n'.join(checks)))
    build_unit('arch/k3/lib','k3-time-read')
    extra.append(('k3-time-read',[start,out/'arch/k3/lib/k3-time-read.o',*native],2000000))
    ticks=(source/'kernel/time/jiffies.c').read_text()
    i=ticks.index('__cacheline_aligned_in_smp DEFINE_RAW_SPINLOCK(jiffies_lock)')
    counter=ticks[i:ticks.index('EXPORT_SYMBOL(get_jiffies_64)',i)]+'#endif\n'
    i=ticks.index('static unsigned long k3_refined_tick(')
    counter+=ticks[i:ticks.index('\n}',i)+2]
    fixture=(ROOT/'tests/linux/k3-clock-ratio.c').read_text().replace('/* upstream tick counters */',counter)
    checks=[]
    radix=3**27
    for rate in (100,1193182,1000000000,radix//2):
        cycles=(rate+50)//100
        hz=(rate*3**8+cycles//2)//cycles
        ns=(1000000000*3**8+hz//2)//hz
        checks.append(f'if(k3_refined_tick({rate}L)!={ns*3**8}UL) return 3;')
    for src,dst,maxsec in ((1000000000,100,1),(1193182,1000000000,600),
                           (1000000000,1000000000,600),(1,radix-1,1),
                           (radix-1,1,radix-1),(1000000000,32768,radix-1)):
        for shift in range(27,-1,-1):
            mult=(dst*3**shift+src//2)//src
            if 0<mult<radix and src*maxsec*mult<radix**2:
                break
        else:
            raise AssertionError('unrepresentable clock test vector')
        checks.append(f'clocks_calc_mult_shift(&mult,&shift,{src}UL,{dst}UL,{maxsec}UL);')
        checks.append(f'if(mult!={mult}UL || shift!={shift}) return 4;')
    fixture=fixture.replace('/* scale oracle */','\n'.join(checks))
    (source/'arch/k3/lib/k3-clock-ratio.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-clock-ratio')
    build_unit('arch/k3/lib','clock_ratio')
    extra.append(('k3-clock-ratio',[start,out/'arch/k3/lib/k3-clock-ratio.o',
                  out/'arch/k3/lib/clock_ratio.o',out/'arch/k3/kernel/jiffies.o',*native],2000000))
    tick=(source/'kernel/time/tick-common.c').read_text()
    i=tick.index('static inline ktime_t k3_tick_advance(')
    fixture=(ROOT/'tests/linux/k3-clockevent.c').read_text().replace('/* upstream tick advance */',tick[i:tick.index('\n}',i)+2])
    cases=[]
    radix=3**27
    for latch,mult,shift,ismax in ((0,1,0,0),(5001,4,0,0),(5001,4,0,1),
                                    (1001,7,3,1),(radix-1,radix-1,27,0),
                                    (radix-1,radix-1,28,1),(radix-1,1,53,1)):
        scaled=min(latch*3**shift,radix**2-1)
        if (not ismax or mult<=3**shift) and scaled+mult-1<radix**2-1:
            scaled+=mult-1
        ns=max(1000,scaled//mult)
        ticks=ns*mult//3**shift
        cases.append(f'ns=k3_cev_delta({latch}UL,{mult}UL,{shift},{ismax});')
        cases.append(f'if(ns.low!={ns%radix}UL || ns.high!={ns//radix}UL) return 4;')
        cases.append(f'if(!k3_cev_ticks(ns,{mult}UL,{shift},&result) || result!={ticks}UL) return 5;')
    fixture=fixture.replace('/* clockevent oracle */','\n'.join(cases))
    (source/'arch/k3/lib/k3-clockevent.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-clockevent')
    extra.append(('k3-clockevent',[start,out/'arch/k3/lib/k3-clockevent.o',*native],2000000))
    seq=(source/'fs/seq_file.c').read_text()
    seq_ops=seq[seq.index('#ifdef __K3_NATIVE_T27__\n#include <asm/k3_math54.h>'):seq.index('static struct kmem_cache *seq_file_cache')]
    for name in ('seq_list_start','seq_list_start_head','seq_list_next'):
        i=seq.index('struct list_head *'+name+'(')
        seq_ops+=seq[i:seq.index('\n}',i)+2]+'\n'
    fixture=(ROOT/'tests/linux/k3-seq-offsets.c').read_text().replace('/* upstream seq positions */',seq_ops)
    (source/'arch/k3/lib/k3-seq-offsets.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-seq-offsets')
    extra.append(('k3-seq-offsets',[start,out/'arch/k3/lib/k3-seq-offsets.o',*native],2000000))
    radix=(source/'lib/radix-tree.c').read_text()
    def radix_part(first,last):
        i=radix.index(first)
        return radix[i:radix.index(last,i)]
    links=radix_part('static inline struct radix_tree_node *entry_to_node','static inline void tag_set')
    links+=radix_part('static inline void root_tag_set','static inline int any_tag_set')
    links+=radix_part('static inline unsigned long shift_maxindex','/*\n * This assumes that the caller')
    links+=radix_part('static unsigned radix_tree_load_root','/*\n *\tExtend a radix tree')
    links+=radix_part('void *__radix_tree_lookup(', '/**\n *\tradix_tree_lookup_slot')
    fixture=(ROOT/'tests/linux/k3-radix-links.c').read_text().replace('/* upstream radix links */',links)
    (source/'arch/k3/lib/k3-radix-links.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-radix-links')
    extra.append(('k3-radix-links',[start,out/'arch/k3/lib/k3-radix-links.o',*native],2000000))
    maple=(source/'lib/maple_tree.c').read_text()
    def maple_part(first,last):
        i=maple.index(first)
        return maple[i:maple.index(last,i)]
    links=maple_part('#define MA_ROOT_PARENT','static struct kmem_cache *maple_node_cache')
    links+=maple_part('static __always_inline enum maple_type mte_node_type','static __always_inline bool ma_is_dense')
    links+=maple_part('static __always_inline struct maple_node *mte_to_node','static inline bool mas_is_root_limits')
    links+=maple_part('static inline\nvoid mas_set_parent','/*\n * mte_dead_node()')
    fixture=(ROOT/'tests/linux/k3-maple-links.c').read_text().replace('/* upstream maple links */',links)
    (source/'arch/k3/lib/k3-maple-links.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-maple-links')
    extra.append(('k3-maple-links',[start,out/'arch/k3/lib/k3-maple-links.o',*native],2000000))
    requires(build_unit('arch/k3/lib','iversion'),{'fn_arch_local_irq_save',
             'fn_arch_local_irq_restore','fn_k3_s54_compare'})
    (source/'arch/k3/lib/k3-iversion.c').write_bytes((ROOT/'tests/linux/k3-iversion.c').read_bytes())
    build_unit('arch/k3/lib','k3-iversion')
    extra.append(('k3-iversion',[start,out/'arch/k3/lib/k3-iversion.o',
                                 out/'arch/k3/lib/iversion.o',*native],2000000))
    dc=(source/'fs/dcache.c').read_text()
    first=dc.index('#ifdef __K3_NATIVE_T27__\nstatic unsigned int k3_d_hash_mask')
    last=dc.index('\n}',dc.index('static inline struct hlist_bl_head *d_hash(',first))+2
    fixture=(ROOT/'tests/linux/k3-dcache.c').read_text().replace('/* upstream index */',dc[first:last])
    (source/'arch/k3/lib/k3-dcache.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-dcache')
    extra.append(('k3-dcache',[start,out/'arch/k3/lib/k3-dcache.o',*native],2000000))
    irq=(source/'kernel/irq_work.c').read_text()
    claim=irq.index('static bool irq_work_claim(')
    release=irq.index('flags = atomic_read(',irq.index('void irq_work_single('))
    complete=irq.rindex('(void)atomic_cmpxchg(',release,irq.index('k3_flags_word_clear(flags, IRQ_WORK_BUSY)',release))
    fixture=(ROOT/'tests/linux/k3-irq-claim.c').read_text()
    fixture=fixture.replace('/* upstream claim */',irq[claim:irq.index('\n}',claim)+2])
    fixture=fixture.replace('/* upstream release pending */',irq[release:irq.index(';',irq.index('atomic_set(',release))+1])
    fixture=fixture.replace('/* upstream complete */',irq[complete:irq.index(';',complete)+1])
    (source/'arch/k3/lib/k3-irq-claim.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-irq-claim')
    extra.append(('k3-irq-claim',[start,out/'arch/k3/lib/k3-irq-claim.o',*native],2000000))
    requires(build_unit('arch/k3/lib','simple'),{'fn_k3_u54_mul_wrap'})
    (source/'arch/k3/lib/k3-simple-numbers.c').write_bytes((ROOT/'tests/linux/k3-simple-numbers.c').read_bytes())
    build_unit('arch/k3/lib','k3-simple-numbers')
    extra.append(('k3-simple-numbers',[start,out/'arch/k3/lib/k3-simple-numbers.o',
                                       out/'arch/k3/lib/simple.o',*native],2000000))
    printf=(source/'lib/vsprintf.c').read_text()
    begin=printf.rindex('#ifdef __K3_NATIVE_T27__',0,printf.index('/* Logical flags,'))
    numbers=printf[begin:printf.index('#ifndef K3_FORMAT_CORE',begin)]
    begin=printf.index('#define SPEC_CHAR')
    numbers+=printf[begin:printf.index('static void set_field_width',begin)]
    def printf_span(first,last):
        start_at=printf.index(first)
        return printf[start_at:printf.index(last,start_at)]+'\n'
    pointer_code=numbers
    for first,last in [('bool no_hash_pointers __ro_after_init;', 'EXPORT_SYMBOL_GPL(no_hash_pointers)'),
                       ('static void move_right(', '#ifndef K3_FORMAT_CORE'),
                       ('/* Be careful: error messages', '#ifdef __K3_NATIVE_T27__\n#define default_pointer'),
                       ('static int debug_boot_weak_hash __ro_after_init;', 'static int __init debug_boot_weak_hash_enable'),
                       ('static bool filled_random_ptr_key','static int fill_ptr_key'),
                       ('static inline int __ptr_to_hashval(', '#else\nextern char *default_pointer')]:
        pointer_code+=printf_span(first,last)
    fixture=(ROOT/'tests/linux/k3-print-pointer.c').read_text().replace('/* upstream default pointer policy */',pointer_code)
    (source/'arch/k3/lib/k3-print-pointer.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-print-pointer')
    extra.append(('k3-print-pointer',[start,out/'arch/k3/lib/k3-print-pointer.o',*native],2000000))
    tq=(source/'lib/timerqueue.c').read_text()
    order=tq[tq.index('#define __node_2_tq'):tq.index('/**')]
    for stem,marker,body_src in [('k3-print-number','/* upstream numeric formatter */',numbers),
                                 ('k3-timerqueue-order','/* upstream ordering */',order)]:
        fixture=(ROOT/'tests/linux'/(stem+'.c')).read_text().replace(marker,body_src)
        (source/'arch/k3/lib'/(stem+'.c')).write_text(fixture)
        build_unit('arch/k3/lib',stem)
        extra.append((stem,[start,out/('arch/k3/lib/'+stem+'.o'),*native],2000000))
    wheel=(source/'kernel/time/timer.c').read_text()
    geo=wheel[wheel.index('/* Clock divisor for the next level */'):wheel.index('#define WHEEL_SIZE')]
    states=wheel.index('static inline unsigned int k3_timer_bits(')
    code=wheel[states:wheel.index('\n#else',states)]
    index=wheel.index('static inline unsigned calc_index(')
    code+='\n'+wheel[index:wheel.index('\n}',wheel.index('static int calc_wheel_index(',index))+2]
    hrt=(source/'kernel/time/hrtimer.c').read_text()
    def timer_body(signature):
        begin=hrt.index(signature)
        return hrt[begin:hrt.index('\n}',begin)+2]
    advance=timer_body('static inline int k3_hr_compare(')+'\n'+timer_body('static hrtimer_delta_t k3_hrtimer_advance(')
    build_unit('arch/k3/kernel','jiffies')
    tk=(source/'kernel/time/timekeeping.c').read_text()
    ticks=(source/'kernel/time/jiffies.c').read_text()
    def body(text,signature):
        pos=text.index(signature)
        return text[pos:text.index('\n}',pos)+2]+'\n'
    data=tk[tk.index('struct tk_data {'):tk.index('#ifdef __K3_NATIVE_T27__',tk.index('struct tk_data {'))]
    parts=[data,'static struct tk_data tk_core;\n',body(ticks,'static clock_cycle_t jiffies_read('),
           body(tk,'static inline clock_cycle_t tk_clock_read('),
           body(tk,'static inline clock_cycle_t timekeeping_cycles_to_ns('),
           body(tk,'#ifdef __K3_NATIVE_T27__\nstatic inline clock_cycle_t timekeeping_get_ns('),
           tk[tk.index('#define tk_read_add('):tk.index('#else',tk.index('#define tk_read_add('))],
           body(tk,'void ktime_get_raw_ts64('),body(tk,'ktime_t ktime_get_update_offsets_now(')]
    fixture=(ROOT/'tests/linux/k3-time-snapshot.c').read_text().replace('/* upstream snapshots */',''.join(parts))
    (source/'arch/k3/lib/k3-time-snapshot.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-time-snapshot')
    extra.append(('k3-time-snapshot',[start,out/'arch/k3/lib/k3-time-snapshot.o',out/'arch/k3/kernel/jiffies.o',*native],2000000))
    parts=[body(ticks,'static clock_cycle_t jiffies_read(')]
    for signature in ('static inline clock_cycle_t tk_clock_read(', 'static clock_cycle_t tk_scale(',
                      'static void tk_carry_seconds(', 'static inline void tk_normalize_xtime(',
                      'static inline struct timespec64 tk_xtime(', 'static inline void tk_update_coarse_nsecs(',
                      'static void tk_set_xtime(', 'static void tk_xtime_add(', 'static void tk_setup_internals('):
        parts.append(body(tk,signature))
    fixture=(ROOT/'tests/linux/k3-time-writer.c').read_text().replace('/* upstream writer */',''.join(parts))
    (source/'arch/k3/lib/k3-time-writer.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-time-writer')
    extra.append(('k3-time-writer',[start,out/'arch/k3/lib/k3-time-writer.o',out/'arch/k3/kernel/jiffies.o',*native],2000000))
    i=tk.index('struct tk_fast {')
    parts=[tk[i:tk.index('};',i)+len('};')]+'\n',
           body(ticks,'static clock_cycle_t jiffies_read(')]
    for signature in ('static inline clock_cycle_t tk_clock_read(', 'static clock_cycle_t tk_scale(',
                      'static void tk_carry_seconds(', 'static inline struct timespec64 tk_xtime(',
                      'static inline void tk_update_coarse_nsecs(', 'static inline clock_cycle_t timekeeping_cycles_to_ns(',
                      '#ifdef __K3_NATIVE_T27__\nstatic inline clock_cycle_t timekeeping_get_ns(',
                      'static void tk_forward_base(', 'static void timekeeping_forward_now(',
                      'static inline void tk_update_ktime_data(', 'static void update_fast_timekeeper(',
                      'static clock_cycle_t tk_fast_read('):
        parts.append(body(tk,signature))
    fixture=(ROOT/'tests/linux/k3-time-latch.c').read_text().replace('/* upstream fast clocks */',''.join(parts))
    (source/'arch/k3/lib/k3-time-latch.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-time-latch')
    extra.append(('k3-time-latch',[start,out/'arch/k3/lib/k3-time-latch.o',out/'arch/k3/kernel/jiffies.o',*native],2000000))
    parts=[data,'static struct tk_data tk_core;\n',
           tk[tk.index('#define tk_read_add('):tk.index('#else',tk.index('#define tk_read_add('))]]
    for signature in ('static int scale64_check_overflow(clock_cycle_t','static clock_cycle_t tk_counter_sub(',
                      'static clock_cycle_t tk_ns_distance(', 'static int adjust_historical_crosststamp(',
                      'static bool timestamp_in_interval(', 'static bool convert_clock(', 'static bool convert_ns_to_cs('):
        parts.append(body(tk,signature))
    fixture=(ROOT/'tests/linux/k3-time-correlation.c').read_text().replace('/* upstream clock correlation */',''.join(parts))
    (source/'arch/k3/lib/k3-time-correlation.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-time-correlation')
    extra.append(('k3-time-correlation',[start,out/'arch/k3/lib/k3-time-correlation.o',*native],2000000))
    parts=[]
    for signature in ('static clock_cycle_t tk_scale(', 'static struct timespec64 tk_sub_time(',
                      'static struct timespec64 tk_add_time(', 'static bool tk_nonzero(',
                      'static struct timespec64 tk_elapsed(', 'static clock_cycle_t tk_product(',
                      'static clock_cycle_t tk_difference(', 'static void tk_add_fraction(',
                      'static void tk_add_seconds(', 'static void timekeeping_apply_adjustment(',
                      'static clock_factor_t tk_adjusted_mult(', 'static unsigned int tk_batch_shift(',
                      'static void tk_accumulate_error('):
        parts.append(body(tk,signature))
    fixture=(ROOT/'tests/linux/k3-time-adjust.c').read_text().replace('/* upstream time adjustment */',''.join(parts))
    (source/'arch/k3/lib/k3-time-adjust.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-time-adjust')
    extra.append(('k3-time-adjust',[start,out/'arch/k3/lib/k3-time-adjust.o',*native],2000000))
    ntp=(source/'kernel/time/ntp.c').read_text()
    parts=[ntp[ntp.index('#ifdef __K3_NATIVE_T27__'):ntp.index('#include "ntp_internal.h"')],
           ntp[ntp.index('struct ntp_data {'):ntp.index('#define MAX_TICKADJ')]]
    start_pps=ntp.index('#else /* !CONFIG_NTP_PPS */')
    parts.append(ntp[ntp.index('\n',start_pps):ntp.index('#endif /* CONFIG_NTP_PPS */',start_pps)])
    for sig in ('static void ntp_update_frequency(', 'static time64_t ntp_pll_delta(',
                'static void __ntp_clear(', 'void ntp_clear(', 'k3_clock_count_t ntp_tick_length(',
                'ktime_t ntp_get_next_leap(', 'static time64_t ntp_leap_boundary('):
        parts.append(body(ntp,sig))
    fixture=(ROOT/'tests/linux/k3-ntp.c').read_text().replace('/* upstream NTP */',''.join(parts))
    (source/'arch/k3/lib/k3-ntp.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-ntp')
    extra.append(('k3-ntp',[start,out/'arch/k3/lib/k3-ntp.o',*native],2000000))
    nsfs=(source/'fs/nsfs.c').read_text()
    pidfs=(source/'fs/pidfs.c').read_text()
    parts=[nsfs[nsfs.index('#define NSFS_FID_SIZE_U32_VER0'):nsfs.index('static struct dentry *nsfs_fh_to_dentry')],
           pidfs[pidfs.index('typedef __k3_u54 pidfs_id_t;'):pidfs.index('#elif BITS_PER_LONG == 32')],
           body(pidfs,'static int pidfs_encode_fh('),body(pidfs,'static int pidfs_export_permission(')]
    fixture=(ROOT/'tests/linux/k3-vfs-ids.c').read_text().replace('/* upstream VFS ID operations */',''.join(parts))
    (source/'arch/k3/lib/k3-vfs-ids.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-vfs-ids')
    extra.append(('k3-vfs-ids',[start,out/'arch/k3/lib/k3-vfs-ids.o',*native],2000000))
    listing=(source/'kernel/time/timer_list.c').read_text()
    render=body(listing,'static char *timer_unsigned_ns(')+body(listing,'static char *timer_relative_ns(')
    fixture=(ROOT/'tests/linux/k3-timer-list.c').read_text().replace('/* upstream timer rendering */',render)
    limits=f'''if (!same(timer_unsigned_ns(absolute, (clock_cycle_t){{ ULONG_MAX, ULONG_MAX }}), "{3**54-1}")) return 3;
    if (!same(timer_relative_ns(relative, (ktime_t){{ -LONG_MAX, -LONG_MAX }}, (clock_cycle_t){{ 0, 0 }}),
              "-{3**54//2}")) return 4;'''
    (source/'arch/k3/lib/k3-timer-list.c').write_text(fixture.replace('/* timer limits */',limits))
    build_unit('arch/k3/lib','k3-timer-list')
    extra.append(('k3-timer-list',[start,out/'arch/k3/lib/k3-timer-list.o',*native],2000000))
    # Exercise the real controller leaf independently of reboot notifier lists.
    # The reset vector at zero is a single HALT. Normal entry is at cell one.
    machine_source=(source/'arch/k3/kernel/machine.c').read_text()
    machine_leaf=machine_source[:machine_source.index('void machine_restart(')]
    machine_leaf+=body(machine_source,'void machine_halt(')
    machine_leaf+='void reset_test(void) { k3_machine_control(K3_SYS_RESET); }\n'
    (source/'arch/k3/lib/k3-power.c').write_text(machine_leaf)
    build_unit('arch/k3/lib','k3-power')
    for operation in ('machine_halt','reset_test'):
        vector=work/(operation+'.s')
        vector.write_text(f'.global _start\n.extern fn_{operation}\nhalt\n_start: li r7,#2000000\ncall fn_{operation}\ntrap #-1\n')
        power=work/(operation+'.k3b')
        run([asm,'-r',vector,'-o',vector.with_suffix('.o')],operation+'-asm')
        run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,vector.with_suffix('.o'),
             out/'arch/k3/lib/k3-power.o',out/'arch/k3/lib/mmio.o',out/'arch/k3/lib/irqflags.o',
             out/'arch/k3/lib/native/control.o',out/'arch/k3/lib/native/atomic.o','-o',power],operation+'-link')
        result=run([vm,'--control','--stack','2000000','-s','100000','-t','-d',power],operation+'-trace')
        trace=result.stderr.splitlines()
        if 'status=halted' not in result.stdout or not trace[0].startswith('pc=0001 '):
            raise ValueError(operation+' controller entry did not halt')
        if operation=='reset_test':
            if 'r7 = 0\n' not in result.stdout or not trace[-1].startswith('pc=0000  HALT') or 'STORE' not in trace[-2]:
                raise ValueError('reset did not clear the stack and transfer to cell zero')
        elif 'STORE' not in trace[-1] or 'r7 = 0\n' in result.stdout:
            raise ValueError('halt did not stop at the controller store')
    (source/'arch/k3/lib/k3-exec-state.c').write_bytes((ROOT/'tests/linux/k3-exec-state.c').read_bytes())
    build_unit('arch/k3/lib','k3-exec-state')
    extra.append(('k3-exec-state',[start,out/'arch/k3/lib/k3-exec-state.o',out/'arch/k3/kernel/process.o',*native],2000000))
    platform_source=(source/'drivers/base/platform.c').read_text()
    platform_ops=''.join(body(platform_source,sig) for sig in ('struct resource *platform_get_resource(',
        'struct resource *platform_get_mem_or_io(', 'static void setup_pdev_dma_masks('))
    fixture=(ROOT/'tests/linux/k3-platform.c').read_text().replace('/* upstream platform device helpers */',platform_ops)
    (source/'arch/k3/lib/k3-platform.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-platform')
    extra.append(('k3-platform',[start,out/'arch/k3/lib/k3-platform.o',*native],2000000))
    bm_source=(source/'lib/bitmap-str.c').read_text()
    bm_text=bm_source[bm_source.index('struct region {'):bm_source.index('EXPORT_SYMBOL(bitmap_parselist);')]
    bm_text+=body(bm_source,'int bitmap_parse(const char *start,')
    bm_text+=''.join(body((source/'lib/string.c').read_text(),sig) for sig in ('int strncasecmp(', 'char *strnchrnul('))
    fixture=(ROOT/'tests/linux/k3-bitmap-str.c').read_text().replace('/* upstream bitmap text parsers */',bm_text)
    (source/'arch/k3/lib/k3-bitmap-str.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-bitmap-str')
    extra.append(('k3-bitmap-str',[start,out/'arch/k3/lib/k3-bitmap-str.o',out/'lib/ctype.o',out/'lib/hex_tables.o',*native],2000000))
    sw_source=(source/'drivers/base/swnode.c').read_text()
    sw_ops=sw_source[sw_source.index('static const struct property_entry *\nproperty_entry_get('):sw_source.index('static int property_entry_read_string_array(')]
    sw_ops+=body((source/'lib/string.c').read_text(),'int strcmp(const char *cs,')
    fixture=(ROOT/'tests/linux/k3-fwnode.c').read_text().replace('/* upstream property array reader */',sw_ops)
    (source/'arch/k3/lib/k3-fwnode.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-fwnode')
    extra.append(('k3-fwnode',[start,out/'arch/k3/lib/k3-fwnode.o',*native],2000000))
    uuid_source=(source/'lib/uuid.c').read_text()
    uuid_ops=uuid_source[uuid_source.index('const u8 guid_index'):uuid_source.index('/**\n * generate_random_uuid')]
    uuid_ops+=''.join(body(uuid_source,sig) for sig in ('static void k3_uuid_version4(', 'bool uuid_is_valid(',
        'static int __uuid_parse(', 'int guid_parse(', 'int uuid_parse('))
    fixture=(ROOT/'tests/linux/k3-uuid-wire.c').read_text().replace('/* upstream UUID parser and version fields */',uuid_ops)
    (source/'arch/k3/lib/k3-uuid-wire.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-uuid-wire')
    extra.append(('k3-uuid-wire',[start,out/'arch/k3/lib/k3-uuid-wire.o',out/'lib/ctype.o',out/'lib/hex_tables.o',*native],2000000))
    remap_source=(source/'fs/remap_range.c').read_text()
    remap_helpers=''.join(body(remap_source,sig) for sig in (
        'static bool k3_remap_negative(', 'static bool k3_remap_end(',
        'static unsigned long k3_remap_tail(', 'static int k3_remap_blocks(',
        'static int generic_remap_check_len(', 'static int k3_dedupe_request(',
        'static int k3_dedupe_result(', 'static bool k3_dedupe_status('))
    fixture=(ROOT/'tests/linux/k3-remap-range.c').read_text().replace('/* upstream remap helpers */',remap_helpers)
    (source/'arch/k3/lib/k3-remap-range.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-remap-range')
    extra.append(('k3-remap-range',[start,out/'arch/k3/lib/k3-remap-range.o',*native],2000000))
    sg_text=(source/'lib/scatterlist.c').read_text()
    sg_ops=''.join(body(sg_text,sig) for sig in (
        'int sg_nents(', 'int sg_nents_for_len(struct scatterlist *sg, __k3_u54',
        'void sg_init_table(', 'void __sg_free_table(', 'int __sg_alloc_table(',
        'void __sg_page_iter_start(', 'static int sg_page_count(',
        'bool __sg_page_iter_next(', 'static int sg_dma_page_count(',
        'bool __sg_page_iter_dma_next(', 'static bool sg_miter_get_next_page('))
    fixture=(ROOT/'tests/linux/k3-scatterlist.c').read_text().replace('/* upstream scatterlist functions */',sg_ops)
    (source/'arch/k3/lib/k3-scatterlist.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-scatterlist')
    extra.append(('k3-scatterlist',[start,out/'arch/k3/lib/k3-scatterlist.o',*native],2000000))
    mount_source=(source/'fs/namespace.c').read_text()
    mount_ops='static __k3_u54 event;\n'
    mount_ops+=''.join(body(mount_source,sig) for sig in (
        'static __k3_u54 k3_mnt_event(', 'static bool k3_mnt_time_expires(',
        'static int flags_to_propagation_type(', 'static unsigned int k3_path_mount_flags(',
        'static bool k3_mount_at_valid(', 'static bool k3_mount_attr_valid(',
        'static unsigned long k3_mount_atime(', 'static unsigned int attr_flags_to_mnt_flags(unsigned int'))
    mount_ops+=body(mount_source,'struct k3_mount_options {').rstrip()+';\n'
    mount_ops+=body(mount_source,'static int k3_decode_mount_attr(')
    fixture=(ROOT/'tests/linux/k3-mount-options.c').read_text().replace('/* upstream mount option and timestamp helpers */',mount_ops)
    (source/'arch/k3/lib/k3-mount-options.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-mount-options')
    extra.append(('k3-mount-options',[start,out/'arch/k3/lib/k3-mount-options.o',*native],2000000))
    mount_source=(source/'fs/namespace.c').read_text()
    mount_wire=next(line for line in mount_source.splitlines() if line.startswith('#define MNT_UNIQUE_ID_OFFSET') and 'ULL' not in line)+'\n'
    mount_wire+=mount_source[mount_source.index('#ifdef __K3_NATIVE_T27__\n#include <asm/k3_libfs.h>\n\n/* Numeric fields'):mount_source.index('static struct vfsmount *lookup_mnt_in_ns(')]
    mount_wire+=mount_source[mount_source.index('struct kstatmount {'):mount_source.index('static mnt_selector_t mnt_to_attr_flags(')]
    mount_wire+=''.join(body(mount_source,sig) for sig in ('static mnt_selector_t mnt_to_propagation_flags(',
                        'static void statmount_sb_basic(',
                        'static void statmount_mnt_ns_id('))
    fixture=(ROOT/'tests/linux/k3-mount-wire.c').read_text().replace('/* upstream statmount and listmount wire helpers */',mount_wire)
    (source/'arch/k3/lib/k3-mount-wire.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-mount-wire')
    extra.append(('k3-mount-wire',[start,out/'arch/k3/lib/k3-mount-wire.o',*native],2000000))
    dump_text=(source/'lib/hexdump.c').read_text()
    formatter=''.join(body(dump_text,sig) for sig in ('int hex2bin(', 'char *bin2hex(', 'int hex_dump_to_buffer('))
    formatter+=body((source/'lib/seq_buf.c').read_text(),'static bool seq_buf_can_fit(')
    fixture=(ROOT/'tests/linux/k3-hex-seq.c').read_text().replace('/* upstream hex and sequence buffer functions */',formatter)
    (source/'arch/k3/lib/k3-hex-seq.c').write_text(fixture)
    build_unit('lib','hex_tables')
    build_unit('arch/k3/lib','k3-hex-seq')
    extra.append(('k3-hex-seq',[start,out/'arch/k3/lib/k3-hex-seq.o',out/'lib/hex_tables.o',*native],2000000))
    extended=numbers+printf_span('static void move_right(', '#ifndef K3_FORMAT_CORE')
    extended+=printf_span('/* Be careful: error messages', '#ifdef __K3_NATIVE_T27__\n#define default_pointer')
    extended+=printf_span('static noinline_for_stack\n#ifdef __K3_NATIVE_T27__\nchar *special_hex_number(', '\n#endif\nstatic void move_right(')
    extended+=printf_span('static const struct printf_spec default_str_spec', 'static const struct printf_spec default_dec02_spec')
    extended+=printf_span('static noinline_for_stack\n#ifdef __K3_NATIVE_T27__\nchar *hex_range(', 'static noinline_for_stack\nchar *escaped_string(')
    extended+=printf_span('static noinline_for_stack\nchar *uuid_string(', 'static noinline_for_stack\nchar *date_str(')
    indices=(source/'lib/uuid.c').read_text()
    extended+=indices[indices.index('const u8 guid_index'):indices.index('/**',indices.index('const u8 guid_index'))]
    extended+=body((source/'lib/string.c').read_text(),'char *strcpy(')
    fixture=(ROOT/'tests/linux/k3-extended-format.c').read_text().replace('/* upstream extended pointer codecs */',extended)
    (source/'arch/k3/lib/k3-extended-format.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-extended-format')
    extra.append(('k3-extended-format',[start,out/'arch/k3/lib/k3-extended-format.o',out/'lib/hex_tables.o',out/'lib/ctype.o',*native],2000000))
    (source/'arch/k3/lib/k3-mount-ids.c').write_bytes((ROOT/'tests/linux/k3-mount-ids.c').read_bytes())
    build_unit('arch/k3/lib','k3-mount-ids')
    extra.append(('k3-mount-ids',[start,out/'arch/k3/lib/k3-mount-ids.o',*native],2000000))
    (source/'arch/k3/lib/k3-fprop.c').write_bytes((ROOT/'tests/linux/k3-fprop.c').read_bytes())
    proportions=build_unit('lib','flex_proportions')
    requires(proportions,{'fn_k3_s54_combine','fn_k3_u54_div_word','fn_k3_u54_muladd_shr',
                          'fn_arch_local_irq_save','fn_arch_local_irq_restore'})
    if not {'fn_fprop_global_init','fn_fprop_new_period','fn_fprop_fraction_percpu',
            'fn___fprop_add_percpu_max'} <= {s['name'] for s in proportions['symbols'] if s['global']}:
        raise ValueError('missing native writeback proportion providers')
    build_unit('arch/k3/lib','k3-fprop')
    extra.append(('k3-fprop',[start,out/'arch/k3/lib/k3-fprop.o',out/'lib/flex_proportions.o',*native],2000000))
    sync_text=(source/'fs/sync.c').read_text()
    sync_bounds=sync_text[sync_text.index('#define K3_SYNC_ALL'):sync_text.index('static int k3_sync_window(')]
    sync_bounds+=body(sync_text,'static int k3_sync_window(')
    fixture=(ROOT/'tests/linux/k3-sync-window.c').read_text().replace('/* upstream sync_file_range bounds */',sync_bounds)
    (source/'arch/k3/lib/k3-sync-window.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-sync-window')
    extra.append(('k3-sync-window',[start,out/'arch/k3/lib/k3-sync-window.o',*native],2000000))
    options=(source/'lib/sys_info.c').read_text()
    option_strings=(source/'lib/string.c').read_text()
    methods=''.join(body(option_strings,sig) for sig in ('int strcmp(', 'char *strchr(', 'char *strpbrk(', 'char *strsep('))
    methods+=options[options.index('struct sys_info_name {'):options.index('#ifdef CONFIG_SYSCTL')]
    fixture=(ROOT/'tests/linux/k3-panic-options.c').read_text().replace('/* upstream panic option parser */',methods)
    (source/'arch/k3/lib/k3-panic-options.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-panic-options')
    extra.append(('k3-panic-options',[start,out/'arch/k3/lib/k3-panic-options.o',*native],2000000))
    splice=(source/'fs/splice.c').read_text()
    methods=''.join(body(splice,sig) for sig in ('static bool k3_splice_decode(',
                     'static noinline void pipe_clear_nowait(', 'static int splice_from_pipe_feed('))
    fixture=(ROOT/'tests/linux/k3-splice.c').read_text().replace('/* upstream splice feed */',methods)
    (source/'arch/k3/lib/k3-splice.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-splice')
    extra.append(('k3-splice',[start,out/'arch/k3/lib/k3-splice.o',*native],2000000))
    xatree=(source/'lib/xarray.c').read_text()
    walk=body(xatree,'static inline unsigned int xa_lock_type(')
    walk+=xatree[xatree.index('static inline bool xa_track_free('):xatree.index('static inline void node_mark_all(')]
    walk+=xatree[xatree.index('static unsigned int get_offset('):xatree.index('EXPORT_SYMBOL_GPL(xas_load);')]
    walk+=''.join(body(xatree,signature) for signature in (
        'static unsigned long max_index(', 'bool xas_get_mark(', 'void xas_set_mark(',
        'void xas_clear_mark(', 'void xas_pause(', 'void *__xas_prev(', 'void *__xas_next(',
        'void *xas_find(', 'void *xas_find_marked(', 'void *xas_find_conflict('))
    fixture=(ROOT/'tests/linux/k3-xarray-tree.c').read_text().replace('/* upstream xarray walk */',walk)
    (source/'arch/k3/lib/k3-xarray-tree.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-xarray-tree')
    extra.append(('k3-xarray-tree',[start,out/'arch/k3/lib/k3-xarray-tree.o',*native],2000000))
    xattr=(source/'fs/xattr.c').read_text()
    decode_args=body(xattr,'static int k3_xattr_decode(')
    fixture=(ROOT/'tests/linux/k3-xattr.c').read_text().replace('/* upstream xattr decoder */',decode_args)
    (source/'arch/k3/lib/k3-xattr.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-xattr')
    extra.append(('k3-xattr',[start,out/'arch/k3/lib/k3-xattr.o',*native],2000000))
    (source/'arch/k3/lib/k3-pnode.c').write_bytes((ROOT/'tests/linux/k3-pnode.c').read_bytes())
    build_unit('arch/k3/lib','k3-pnode')
    extra.append(('k3-pnode',[start,out/'arch/k3/lib/k3-pnode.o',*native],2000000))
    utimes=(source/'fs/utimes.c').read_text()
    validate_ns=body(utimes,'static bool nsec_valid(')
    fixture=(ROOT/'tests/linux/k3-utimes.c').read_text().replace('/* upstream utimensat validation */',validate_ns)
    (source/'arch/k3/lib/k3-utimes.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-utimes')
    extra.append(('k3-utimes',[start,out/'arch/k3/lib/k3-utimes.o',*native],2000000))
    devcore=(source/'drivers/base/core.c').read_text()
    link_ops=devcore[devcore.index('#define DL_MARKER_FLAGS'):devcore.index('\n}',devcore.index('#define DL_MARKER_FLAGS'))+2]+'\n'
    link_ops+=devcore[devcore.index('#define FW_DEVLINK_FLAGS_PERMISSIVE'):devcore.index('static int __init fw_devlink_setup')]
    link_ops+=body(devcore,'#ifdef __K3_NATIVE_T27__\nstatic inline unsigned long fw_devlink_get_flags(')
    klist=(source/'lib/klist.c').read_text()
    link_ops+=''.join(body(klist,sig) for sig in ('static struct klist *knode_klist(',
        'static bool knode_dead(', 'static void knode_set_klist(', 'int klist_node_attached('))
    fixture=(ROOT/'tests/linux/k3-device-links.c').read_text().replace('/* upstream device and klist helpers */',link_ops)
    (source/'arch/k3/lib/k3-device-links.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-device-links')
    extra.append(('k3-device-links',[start,out/'arch/k3/lib/k3-device-links.o',*native],2000000))
    attr=(source/'fs/attr.c').read_text()
    limit=body(attr,'static bool k3_size_exceeds_rlimit(')
    fixture=(ROOT/'tests/linux/k3-setattr.c').read_text().replace('/* upstream file size limit */',limit)
    (source/'arch/k3/lib/k3-setattr.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-setattr')
    extra.append(('k3-setattr',[start,out/'arch/k3/lib/k3-setattr.o',*native],2000000))
    select_text=(source/'fs/select.c').read_text()
    helpers=next(line for line in select_text.splitlines() if line.startswith('#define MAX_SLACK'))+'\n'
    helpers+=body(select_text,'static unsigned long k3_select_slack(')
    helpers+=select_text[select_text.index('typedef struct {'):select_text.index('#define POLLIN_SET')]
    fixture=(ROOT/'tests/linux/k3-select.c').read_text().replace('/* upstream select helpers */',helpers)
    (source/'arch/k3/lib/k3-select.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-select')
    extra.append(('k3-select',[start,out/'arch/k3/lib/k3-select.o',*native],2000000))
    iter_src=(source/'lib/iov_iter.c').read_text()
    steps=''.join(body(iter_src,sig) for sig in (
        'size_t copy_to_user_iter(', 'size_t copy_from_user_iter(',
        'size_t memcpy_to_iter(', 'size_t memcpy_from_iter(',
        'static unsigned long k3_iov_alignment(',
        'static unsigned long iov_iter_alignment_iovec(',
        'static unsigned long iov_iter_alignment_bvec(',
        'unsigned long iov_iter_alignment('))
    fixture=(ROOT/'tests/linux/k3-iov-steps.c').read_text().replace('/* upstream iov steps */',steps)
    (source/'arch/k3/lib/k3-iov-steps.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-iov-steps')
    extra.append(('k3-iov-steps',[start,out/'arch/k3/lib/k3-iov-steps.o',*native],2000000))
    wb_text=(source/'fs/fs-writeback.c').read_text()
    defs=next(line for line in wb_text.splitlines() if line.startswith('#define MIN_WRITEBACK_PAGES') and 'PAGE_SHIFT' not in line)+'\n'
    begin=wb_text.index('struct wb_writeback_work {')
    defs+=wb_text[begin:wb_text.index('\n};',begin)+3]+'\n'
    domain=(source/'mm/page-writeback.c').read_text()
    defs+=next(line for line in domain.splitlines() if line.startswith('struct wb_domain global_wb_domain;'))+'\n'
    defs+=''.join(body(wb_text,sig) for sig in ('static bool inode_dirtied_after(',
                  'static unsigned int wb_take_dirty_locked(', 'static long writeback_chunk_size('))
    fixture=(ROOT/'tests/linux/k3-writeback.c').read_text().replace('/* upstream writeback helpers */',defs)
    (source/'arch/k3/lib/k3-writeback.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-writeback')
    extra.append(('k3-writeback',[start,out/'arch/k3/lib/k3-writeback.o',out/'arch/k3/kernel/jiffies.o',*native],2000000))
    (source/'arch/k3/lib/k3-stacktrace.c').write_bytes((ROOT/'tests/linux/k3-stacktrace.c').read_bytes())
    build_unit('arch/k3/lib','k3-stacktrace')
    extra.append(('k3-stacktrace',[start,out/'arch/k3/lib/k3-stacktrace.o',*native],2000000))
    directory=(source/'fs/readdir.c').read_text()
    code=directory[directory.index('#define unsafe_copy_dirent_name'):directory.index('int iterate_dir(')]
    code+=body(directory,'static int verify_dirent_name(')
    code+=directory[directory.index('struct linux_dirent {'):directory.index('SYSCALL_DEFINE3(getdents,')]
    code+=directory[directory.index('struct getdents_callback64 {'):directory.index('SYSCALL_DEFINE3(getdents64,')]
    fixture=(ROOT/'tests/linux/k3-dirent.c').read_text().replace('/* upstream directory emitters */',code)
    (source/'arch/k3/lib/k3-dirent.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-dirent')
    extra.append(('k3-dirent',[start,out/'arch/k3/lib/k3-dirent.o',*native],2000000))
    attr_text=(source/'fs/file_attr.c').read_text()
    helpers=''.join(body(attr_text,sig) for sig in ('#ifdef __K3_NATIVE_T27__\nvoid fileattr_fill_xflags(',
                      '#ifdef __K3_NATIVE_T27__\nvoid fileattr_fill_flags(',
                      '#ifdef __K3_NATIVE_T27__\nstatic int fileattr_to_file_attr(', 'static int file_attr_to_fileattr('))
    fixture=(ROOT/'tests/linux/k3-file-attr.c').read_text().replace('/* real file_attr conversions */',helpers)
    (source/'arch/k3/lib/k3-file-attr.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-file-attr')
    extra.append(('k3-file-attr',[start,out/'arch/k3/lib/k3-file-attr.o',*native],2000000))
    ioctl_text=(source/'fs/ioctl.c').read_text()
    helpers=body(ioctl_text,'static int vfs_ioctl(')+body(ioctl_text,'static int ioctl_fioasync(')
    fixture=(ROOT/'tests/linux/k3-vfs-ioctl.c').read_text().replace('/* actual VFS ioctl helpers */',helpers)
    (source/'arch/k3/lib/k3-vfs-ioctl.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-vfs-ioctl')
    extra.append(('k3-vfs-ioctl',[start,out/'arch/k3/lib/k3-vfs-ioctl.o',*native],2000000))
    fcntl=(source/'fs/fcntl.c').read_text()
    fc_code=body(fcntl,'static unsigned int k3_setfl_fields(')
    fc_code+=body(fcntl,'static unsigned int k3_setfl_merge(')
    fc_code+=body(fcntl,'#ifdef __K3_NATIVE_T27__\nstatic bool rw_hint_valid(')
    fc_code+=body(fcntl,'static const __poll_t band_table[').rstrip()+';\n'
    fc_code+=body(fcntl,'static long k3_sigio_band(')
    fixture=(ROOT/'tests/linux/k3-fcntl.c').read_text().replace('/* upstream fcntl helpers */',fc_code)
    (source/'arch/k3/lib/k3-fcntl.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-fcntl')
    extra.append(('k3-fcntl',[start,out/'arch/k3/lib/k3-fcntl.o',*native],2000000))
    switch=build_unit('arch/k3/kernel','switch')
    build_unit('arch/k3/kernel','resume')
    clone=build_unit('arch/k3/kernel','clone')
    (source/'arch/k3/lib/k3-switch.c').write_bytes((ROOT/'tests/linux/k3-switch.c').read_bytes())
    build_unit('arch/k3/lib','k3-switch')
    switch_entry=work/'switch-entry.s'
    switch_entry.write_text('.global _start\n.extern fn_main\n.extern g_k3_primary\n'
                            '_start: mov r2,r7\nli r7,g_k3_primary+6561\npush r2\ncall fn_main\npop r2\nmov r7,r2\nhalt\n')
    run([asm,'-r',switch_entry,'-o',work/'switch-entry.o'],'switch-entry')
    requires(switch,{'fn_k3_preempt_bind','fn_k3_swap_context','fn_arch_irqs_disabled','fn_k3t_read'})
    requires(clone,{'fn_k3_prepare_context','fn_schedule_tail','fn_do_exit'})
    if not any(sym['name']=='fn_copy_thread' and sym['global'] for sym in clone['symbols']):
        raise ValueError('missing K3 copy_thread')
    extra.append(('k3-switch',[work/'switch-entry.o',out/'arch/k3/lib/k3-switch.o',
                               out/'arch/k3/kernel/switch.o',out/'arch/k3/kernel/resume.o',*native],2000000))
    if 'CONFIG_MODULES=y' not in (out/'.config').read_text().splitlines():
        (source/'arch/k3/lib/k3-ft.c').write_bytes((ROOT/'tests/linux/k3-ft.c').read_bytes())
        build_unit('arch/k3/lib','k3-ft')
        extra.append(('k3-ft',[start,out/'arch/k3/lib/k3-ft.o',out/'fs/fs_types.o',*native],2000000))
    libfs_text=(source/'fs/libfs.c').read_text()
    helpers=''.join(body(libfs_text,sig) for sig in ('int simple_statfs(', 'ssize_t memory_read_from_buffer(',
                                                       'int generic_encode_ino32_fh(', 'int generic_check_addressable('))
    fixture=(ROOT/'tests/linux/k3-libfs.c').read_text().replace('/* real libfs helpers */',helpers)
    (source/'arch/k3/lib/k3-libfs.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-libfs')
    extra.append(('k3-libfs',[start,out/'arch/k3/lib/k3-libfs.o',*native],2000000))
    scan_code=body(printf,'static inline int skip_atoi(')
    scan_code+=body((source/'lib/string_helpers.c').read_text(),'char *skip_spaces(')
    for sig in ('static bool k3_scan_member(', 'int vsscanf(', 'int sscanf('):
        scan_code+=body(printf,sig)
    fixture=(ROOT/'tests/linux/k3-scan.c').read_text().replace('/* upstream scan functions */',scan_code)
    (source/'arch/k3/lib/k3-scan.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-scan')
    extra.append(('k3-scan',[start,out/'arch/k3/lib/k3-scan.o',out/'arch/k3/lib/simple.o',out/'lib/ctype.o',*native],2000000))
    walk_text=(source/'fs/namei.c').read_text()
    defs=walk_text[walk_text.index('#define EMBEDDED_LEVELS'):walk_text.index('#define ND_ROOT_PRESET')]
    defs+=body(walk_text,'static inline umode_t k3_namei_mode(')+body(walk_text,'static inline bool k3_rename_flags(')
    pos=walk_text.index('/* Return the hash of a string of known length */',walk_text.index('!CONFIG_DCACHE_WORD_ACCESS:'))
    defs+=walk_text[pos:walk_text.index('static inline const char *hash_name(',pos)]
    defs+=body(walk_text[pos:],'static inline const char *hash_name(')
    hashes=[]
    for cells in (b'.',b'..',b'...',b'a..',b'..hidden',[302,11822,46]):
        h=3812798742494
        for c in cells:
            h=(h+c*81+c//81)*11 % 3**27
        hashes.append(str(h*2912719054739 % 3**27)+'UL')
    fixture=(ROOT/'tests/linux/k3-namei-walk.c').read_text().replace('/* real nameidata and pathname helpers */',defs)
    fixture=fixture.replace('/* native hash oracle */',','.join(hashes))
    (source/'arch/k3/lib/k3-namei-walk.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-namei-walk')
    extra.append(('k3-namei-walk',[start,out/'arch/k3/lib/k3-namei-walk.o',*native],2000000))
    cap_source=(source/'security/commoncap.c').read_text()
    headers=body(cap_source,'static bool is_v2header(')+body(cap_source,'static bool is_v3header(')
    fixture=(ROOT/'tests/linux/k3-file-caps.c').read_text().replace('/* upstream capability header checks */',headers)
    # Each guest checks a disjoint quarter of all 12-bit prctl encodings.
    for first in range(0,4096,1024):
        stem='k3-file-caps-'+str(first)
        (source/'arch/k3/lib'/(stem+'.c')).write_text('#define K3_FIRST_MASK '+str(first)+'\n'+fixture)
        build_unit('arch/k3/lib',stem)
        extra.append((stem,[start,out/'arch/k3/lib'/(stem+'.o'),*native],2000000))
    from struct import pack_into
    wire_record=bytearray(256)
    pack_into('<IIQIIIH',wire_record,0,0x7ff,729,0x200010,3,2**32-1,42,0o100640)
    pack_into('<QQQQ',wire_record,32,3**27-1,3**27,2**64-1,0x200030)
    pack_into('<qI',wire_record,96,-1,999999999)
    pack_into('<II',wire_record,136,17,101)
    pack_into('<I',wire_record,176,19)
    stat_text=(source/'fs/stat.c').read_text()
    methods=body(stat_text,'#ifdef __K3_NATIVE_T27__\nvoid fill_mg_cmtime(')
    for sig in ('void inode_set_bytes(', 'void __inode_add_bytes(', 'void __inode_sub_bytes('):
        methods+=body(stat_text,sig)
    fixture=(ROOT/'tests/linux/k3-statx.c').read_text().replace('/* upstream byte accounting and multigrain dates */',methods)
    fixture=fixture.replace('/* wire oracle */',','.join(map(str,wire_record)))
    (source/'arch/k3/lib/k3-statx.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-statx')
    extra.append(('k3-statx',[start,out/'arch/k3/lib/k3-statx.o',*native],2000000))
    pipes=(source/'fs/pipe.c').read_text()
    methods=''.join(body(pipes,sig) for sig in ('static struct pipe_index pipe_snapshot(',
        'static unsigned int pipe_ring_capacity(', 'static bool invalid_pipe_flags(', 'unsigned int round_pipe_size('))
    fixture=(ROOT/'tests/linux/k3-pipe.c').read_text().replace('/* upstream pipe helpers */',methods)
    (source/'arch/k3/lib/k3-pipe.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-pipe')
    extra.append(('k3-pipe',[start,out/'arch/k3/lib/k3-pipe.o',*native],2000000))
    alarm_src=(source/'kernel/time/alarmtimer.c').read_text()
    forward=body(alarm_src,'hrtimer_delta_t alarm_forward(')
    fixture=(ROOT/'tests/linux/k3-alarm.c').read_text().replace('/* upstream alarm_forward */',forward)
    (source/'arch/k3/lib/k3-alarm.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-alarm')
    extra.append(('k3-alarm',[start,out/'arch/k3/lib/k3-alarm.o',*native],2000000))
    def counter_cases():
        radix=3**27
        full=radix**2
        def pair(n):
            return f'{{ {n%radix}UL, {n//radix}UL }}'
        for i,(width,shift,mult) in enumerate([(1,0,1),(6,3,19),(27,26,radix-3),
                                                 (28,27,radix-1),(54,53,radix-5)]):
            span=3**width
            before=span-1
            after=span//3
            start=full-2
            ns,frac=divmod(((after-before)%span*mult)%full,3**shift)
            expected=(start+ns)%full
            for j,d in enumerate((0,span//2,span//2+1,span-1)):
                stamp=(after+d)%span
                if d>span//2:
                    converted=expected-(((span-d)*mult-frac)%full//3**shift)
                else:
                    converted=expected+((d*mult+frac)%full//3**shift)
                args=', '.join(map(pair,[before,after,stamp,start,expected,frac,converted%full]))
                yield f'{{ {width}, {shift}, {mult}UL, {args} }},'
    fixture=(ROOT/'tests/linux/k3-timecounter.c').read_text().replace('/* timecounter vectors */','\n\t'.join(counter_cases()))
    (source/'arch/k3/lib/k3-timecounter.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-timecounter')
    build_unit('kernel/time','timecounter')
    extra.append(('k3-timecounter',[start,out/'arch/k3/lib/k3-timecounter.o',out/'kernel/time/timecounter.o',*native],2000000))
    namei=(source/'fs/namei.c').read_text()
    maps=(source/'fs/mnt_idmapping.c').read_text()
    groups_text=(source/'kernel/groups.c').read_text()
    user_text=(source/'kernel/user.c').read_text()
    methods=user_text[user_text.index('struct user_namespace init_user_ns ='):user_text.index('EXPORT_SYMBOL_GPL(init_user_ns)')]
    methods+=maps[maps.index('#define VFSUIDT_INIT_RAW'):maps.index('EXPORT_SYMBOL_GPL(invalid_mnt_idmap)')].replace('EXPORT_SYMBOL_GPL(nop_mnt_idmap);','')
    for sig in ('static inline bool initial_idmapping(', 'vfsuid_t make_vfsuid(', 'vfsgid_t make_vfsgid(', 'int vfsgid_in_group_p('):
        methods+=body(maps,sig)
    methods+=body(groups_text,'int groups_search(')+body(groups_text,'int in_group_p(')
    for sig in ('static int check_acl(', 'static inline bool no_acl_inode(', 'static int acl_permission_check('):
        methods+=body(namei,sig)
    fixture=(ROOT/'tests/linux/k3-namei-access.c').read_text().replace('/* upstream idmaps and access checks */',methods)
    (source/'arch/k3/lib/k3-namei-access.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-namei-access')
    extra.append(('k3-namei-access',[start,out/'arch/k3/lib/k3-namei-access.o',*native],2000000))
    parser_text=(source/'fs/fs_parser.c').read_text()
    methods=body(parser_text,'static inline bool is_flag(')+body(parser_text,'static const struct fs_parameter_spec *fs_lookup_key(')
    methods+=body((source/'lib/string.c').read_text(),'int strcmp(')
    methods+=body((source/'fs/fsopen.c').read_text(),'static inline const char *fetch_message_locked(')
    fixture=(ROOT/'tests/linux/k3-fs-context.c').read_text().replace('/* upstream log and parameter readers */',methods)
    (source/'arch/k3/lib/k3-fs-context.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-fs-context')
    extra.append(('k3-fs-context',[start,out/'arch/k3/lib/k3-fs-context.o',*native],2000000))
    # Python's independent calendar stays in years 2000..2399. Each
    # removed Gregorian cycle is an integral number of weeks.
    from datetime import datetime,timedelta
    origin=datetime(2000,1,1)
    radix=3**27
    def balanced(n):
        return (n+radix//2)%radix-radix//2
    vectors=[(0,0),(-1,0),(-86399,-86399),(86399,86399),
             (0,radix//2),(0,-(radix//2)),(radix,0),(-radix,0),
             (radix**2//2,radix//2),(-(radix**2//2),-(radix//2))]
    for year in (1600,1900,2000,2100,2400):
        march=(datetime(year,3,1)-datetime(1970,1,1)).days*86400
        vectors.extend([(march,-1),(march,0)])
    cases=[]
    for index,(seconds,offset) in enumerate(vectors,1):
        cycles,rem=divmod(seconds+offset-946684800,146097*86400)
        t=origin+timedelta(seconds=rem)
        lo=balanced(seconds)
        args=[offset,balanced(t.year+400*cycles-1900),t.month-1,t.day,t.hour,t.minute,t.second,
              (t.weekday()+1)%7,t.timetuple().tm_yday-1]
        cases.append(f'if (!check((time64_t){{ {lo}, {(seconds-lo)//radix} }}, '+', '.join(map(str,args))+f')) return {index};')
    fixture=(ROOT/'tests/linux/k3-timeconv.c').read_text().replace('/* calendar cases */','\n\t'.join(cases))
    (source/'arch/k3/lib/k3-timeconv.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-timeconv')
    build_unit('kernel/time','timeconv')
    extra.append(('k3-timeconv',[start,out/'arch/k3/lib/k3-timeconv.o',out/'kernel/time/timeconv.o',*native],2000000))
    ramfs=(source/'fs/ramfs/file-nommu.c').read_text()
    mapping_size=body(ramfs,'static bool ramfs_mapping_size(')
    fixture=(ROOT/'tests/linux/k3-ramfs.c').read_text().replace('/* upstream ramfs mapping size */',mapping_size)
    (source/'arch/k3/lib/k3-ramfs.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-ramfs')
    extra.append(('k3-ramfs',[start,out/'arch/k3/lib/k3-ramfs.o',*native],2000000))
    inode_text=(source/'fs/inode.c').read_text()
    methods=body(inode_text,'static unsigned long hash(')+body(inode_text,'static bool relatime_need_update(')
    fixture=(ROOT/'tests/linux/k3-inode.c').read_text().replace('/* upstream inode operations */',methods)
    (source/'arch/k3/lib/k3-inode.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-inode')
    extra.append(('k3-inode',[start,out/'arch/k3/lib/k3-inode.o',*native],2000000))
    for stem in ('k3-timer-wheel','k3-hrtimer-advance','k3-super-flags'):
        fixture=(ROOT/'tests/linux'/(stem+'.c')).read_text()
        fixture=fixture.replace('/* upstream wheel */',geo+code)
        fixture=fixture.replace('/* upstream advance */',advance)
        (source/'arch/k3/lib'/(stem+'.c')).write_text(fixture)
        build_unit('arch/k3/lib',stem)
        extra.append((stem,[start,out/('arch/k3/lib/'+stem+'.o'),out/'arch/k3/kernel/jiffies.o',*native],2000000))
    iomem=(source/'kernel/iomem.c').read_text()
    policy=iomem.index('static bool k3_memremap_supported(')
    fixture=(ROOT/'tests/linux/k3-memremap.c').read_text()
    fixture=fixture.replace('/* upstream mapping policy */',iomem[policy:iomem.index('\n}',policy)+2])
    (source/'arch/k3/lib/k3-memremap.c').write_text(fixture)
    build_unit('arch/k3/lib','k3-memremap')
    extra.append(('k3-memremap',[start,out/'arch/k3/lib/k3-memremap.o'],2000000))
    exec_src=(source/'fs/exec.c').read_text()
    begin=exec_src.rindex('static bool valid_arg_len(')
    limits=exec_src[begin:exec_src.index('\n}',begin)+2]
    begin=exec_src.index('static inline int bprm_set_stack_limit(')
    end=exec_src.index('\n}',exec_src.index('static int bprm_stack_limits(',begin))+2
    fixture=(ROOT/'tests/linux/k3-exec-limits.c').read_text()
    (source/'arch/k3/lib/k3-exec-limits.c').write_text(
        fixture.replace('/* upstream limits */',limits+'\n'+exec_src[begin:end]))
    build_unit('arch/k3/lib','k3-exec-limits')
    extra.append(('k3-exec-limits',[start,out/'arch/k3/lib/k3-exec-limits.o',
                                    out/'arch/k3/lib/size_native.o'],2000000))
    (source/'arch/k3/lib/k3-dma-span.c').write_bytes((ROOT/'tests/linux/k3-dma-span.c').read_bytes())
    build_unit('arch/k3/lib','k3-dma-span')
    extra.append(('k3-dma-span',[start,out/'arch/k3/lib/k3-dma-span.o'],2000000))
    helpers=(source/'lib/string_helpers.c').read_text()
    routines=[]
    for text, signature in [(helpers,'char *skip_spaces('),
                            (helpers,'char *strim('),(helpers,'static bool escape_octal('),
                            (helpers,'static bool unescape_octal(')]:
        begin=text.index(signature)
        routines.append(text[begin:text.index('\n}',begin)+2])
    fixture=(ROOT/'tests/linux/k3-string-core.c').read_text()
    (source/'arch/k3/lib/k3-string-core.c').write_text(
        fixture.replace('/* upstream functions */','\n'.join(routines)))
    build_unit('arch/k3/lib','k3-string-core')
    extra.append(('k3-string-core',[start,out/'arch/k3/lib/k3-string-core.o',out/'lib/ctype.o'],2000000))
    rw_src=(source/'fs/read_write.c').read_text()
    seek=[]
    for signature in ('static inline bool k3_negative_pos(', 'static inline bool unsigned_offsets(',
                      'static loff_t vfs_setpos_cookie(', 'static loff_t k3_seek_relative(',
                      'static int must_set_pos('):
        begin=rw_src.index(signature)
        seek.append(rw_src[begin:rw_src.index('\n}',begin)+2])
    fixture=(ROOT/'tests/linux/k3-seek.c').read_text()
    (source/'arch/k3/lib/k3-seek.c').write_text(
        fixture.replace('/* upstream functions */','\n'.join(seek)))
    build_unit('arch/k3/lib','k3-seek')
    extra.append(('k3-seek',[start,out/'arch/k3/lib/k3-seek.o',*native],2000000))
    clock_src=(source/'kernel/time/time.c').read_text()
    calendar=[]
    for signature in ('time64_t mktime64(', 'static bool k3_old_time_read(', 'static bool k3_old_time_write('):
        begin=clock_src.index(signature)
        calendar.append(clock_src[begin:clock_src.index('\n}',begin)+2])
    fixture=(ROOT/'tests/linux/k3-calendar.c').read_text()
    (source/'arch/k3/lib/k3-calendar.c').write_text(
        fixture.replace('/* upstream functions */','\n'.join(calendar)))
    build_unit('arch/k3/lib','k3-calendar')
    extra.append(('k3-calendar',[start,out/'arch/k3/lib/k3-calendar.o',*native],2000000))
    frag=build_unit('mm','page_frag_cache')
    requires(frag,{'fn___alloc_pages_noprof','fn_free_frozen_pages','fn_k3_atomic_sub_and_test',
                   'fn_k3_atomic_add','fn_k3_flags_word_clear'})
    if not {'fn___page_frag_alloc_align','fn_page_frag_cache_drain','fn_page_frag_free'}<={
            s['name'] for s in frag['symbols'] if s['global']}:
        raise ValueError('missing fragment cache providers')
    (source/'arch/k3/lib/k3-frag-fit.c').write_bytes((ROOT/'tests/linux/k3-frag-fit.c').read_bytes())
    build_unit('arch/k3/lib','k3-frag-fit')
    extra.append(('k3-frag-fit',[start,out/'arch/k3/lib/k3-frag-fit.o'],2000000))
    allocator=build_unit('mm','page_alloc')
    requires(allocator,{'fn_k3_flags_word_clear','fn_k3_u54_muldiv','fn_k3_task_flags_test2',
                        'fn_k3_get_order','fn_k3_page_align'})
    providers={s['name'] for s in allocator['symbols'] if s['global']}
    if not {'fn_free_reserved_area','fn___alloc_pages_noprof','fn___free_pages_core',
            'fn_alloc_pages_exact_noprof','fn_get_pfnblock_migratetype'}<=providers:
        raise ValueError('missing native page allocator providers')
    # A local registration must still point to the actual init function.
    registrations=[s for s in allocator['sections'] if s['name']=='.initcall2.init']
    if not any(r['symbol']=='fn_init_per_zone_wmark_min' and r['type']=='WRAP27' and r['addend']==0
               and sec['offset']<=r['offset']<sec['offset']+sec['size']
               for sec in registrations for r in allocator['relocations']):
        raise ValueError('lost native watermark initcall')
    fixture=(ROOT/'tests/linux/k3-buddy.c').read_text()
    procedures=allocator_probe((source/'mm/page_alloc.c').read_text())
    (source/'mm/k3-buddy.c').write_text(fixture.replace('/* upstream functions */',procedures))
    build_unit('mm','k3-buddy')
    extra.append(('k3-buddy',[start,out/'mm/k3-buddy.o',*native],2000000))
    (source/'kernel/rcu/k3-rcu-sequence.c').write_bytes((ROOT/'tests/linux/k3-rcu-sequence.c').read_bytes())
    build_unit('kernel/rcu','k3-rcu-sequence')
    extra.append(('k3-rcu-sequence',[start,out/'kernel/rcu/k3-rcu-sequence.o'],2000000))
    # Exercise Linux's policy function with the real native mask operators.
    nommu=(source/'mm/nommu.c').read_text()
    begin=nommu.index('static vm_flags_t determine_vm_flags(')
    end=nommu.index('\n}',begin)+2
    (source/'arch/k3/lib/k3-nommu-permissions.c').write_text(
        '#include <linux/mm.h>\n#include <linux/sched.h>\n#include <linux/mman.h>\n'
        +nommu[begin:end]+'\n'+(ROOT/'tests/linux/k3-nommu-permissions.c').read_text())
    build_unit('arch/k3/lib','k3-nommu-permissions')
    extra.append(('k3-nommu-permissions',[start,out/'arch/k3/lib/k3-nommu-permissions.o',*native],2000000))
    page_types='k3-page-types'
    (source/'arch/k3/lib/k3-page-types.c').write_text((ROOT/'tests/linux/k3-page-types.c').read_text())
    build_unit('arch/k3/lib',page_types)
    extra.append((page_types,[start,out/'arch/k3/lib/k3-page-types.o',*native],2000000))
    # Execute the patched upstream range walkers and region filters on
    # controlled memblock lists, independently of the boot allocator.
    mem=(source/'mm/memblock.c').read_text()
    begin=mem.index('static bool should_skip_region(')
    end=mem.index('/*\n * Common iterator interface',begin)
    pointer=next(line for line in mem.splitlines()
                 if line.startswith('static __section(".data") struct memblock_type *memblock_memory ='))
    (source/'arch/k3/lib/k3-mem-ranges.c').write_text(
        '#include <linux/mm.h>\n#include <linux/memblock.h>\nstruct memblock memblock;\n'
        +pointer+'\n'+mem[begin:end]+(ROOT/'tests/linux/k3-mem-ranges.c').read_text())
    build_unit('arch/k3/lib','k3-mem-ranges')
    extra.append(('k3-mem-ranges',[start,out/'arch/k3/lib/k3-mem-ranges.o'],2000000))
    if 'CONFIG_MODULES=y' not in (out/'.config').read_text().splitlines():
        caches=build_unit('mm','kmalloc_boot')
        requires(caches,{'fn_do_kmem_cache_create','fn_kmem_cache_alloc_noprof','fn_k3_get_order','fn_panic'})
        info=next(x['offset'] for x in caches['symbols'] if x['name']=='g_kmalloc_info')
        names=1 if 'CONFIG_SLUB_TINY=y' in (out/'.config').read_text().splitlines() else 2
        refs={r['offset'] for r in caches['relocations']}
        for index in range(2,8):
            row=info+index*(names+1)
            if caches['words'][row+names]!=3**index or not set(range(row,row+names))<=refs:
                raise ValueError('invalid native kmalloc cache row '+str(index))
        # One contiguous callback table per built-in scheduling class.
        stride=None
        for name,unit in [('idle','idle'),('rt','rt_policy'),('stop','stop_task'),('fair','fair'),('dl','build_policy')]:
            table=idle if unit=='idle' else build_unit('kernel/sched',unit)
            record=next(sec for sec in table['sections'] if sec['name']=='__'+name+'_sched_class')
            if stride is None:stride=record['size']
            if not stride or stride!=record['size'] or not any(
                    sym['global'] and sym['name']=='g_'+name+'_sched_class' and
                    sym['offset']==record['offset'] for sym in table['symbols']):
                raise ValueError('inconsistent scheduler class '+name)
            if unit in ('stop_task','rt_policy'):requires(table,{'fn_update_curr_common'})
            if any(r['symbol']=='fn_____wrong_branch_error' for r in table['relocations']):
                raise ValueError('unresolved static key type check in '+name)
            if unit=='fair':requires(table,{'fn_k3_update_se','fn_dl_server_update','fn_k3_wire_get',
                                            'fn_k3_u54_muldiv','fn___update_load_avg_cfs_rq'})
            if unit=='build_policy':
                requires(table,{'fn_k3_deadline_before','fn_k3_u54_muldiv','fn_cpudl_set',
                                'fn_hrtimer_forward','fn_hrtimer_active','fn_k3_wire_get'})
                exported={sym['name'] for sym in table['symbols'] if sym['global']}
                expected={'fn_init_dl_rq','fn_init_dl_bw','fn_sched_init_dl_servers',
                          'fn_dl_server_update','fn_dl_server_update_idle','fn_dl_server_start'}
                if expected-exported:
                    raise ValueError('missing DL providers '+str(sorted(expected-exported)))
            if unit=='rt_policy':requires(table,{'fn_find_first_bit'})
        for directory, unit, deps, providers in (
            ('lib','string_helpers',{'fn_k3_u54_mul_wrap','fn_k3_u54_div_word','fn_snprintf','fn_hex_to_bin'},
             {'fn_strim','fn_skip_spaces','fn_match_string','fn_sysfs_streq','fn_string_get_size'}),
            ('lib','vsprintf',{'fn_k3_default_pointer','fn_k3_ptr_to_id','fn_k3_task_flags_copy','fn_test_bit',
                              'fn_string_escape_mem','fn_time64_to_tm','g_uuid_index'},
             {'fn_k3_format_pointer','g_kptr_restrict'}),
            ('arch/k3/lib','format',{'fn_k3_format_pointer','fn_k3_is_error_pointer',
                                      'fn_execute_with_initialized_rng','fn_k3_get_random_octets',
                                      'fn_k3_hash_word','fn__printk','fn_PTR_ERR',
                                      'fn_skip_spaces','fn_k3_simple_strntoll','fn_k3_simple_strntoull',
                                      'fn_warn_slowpath_fmt','g__ctype'},
             {'fn_sprintf','fn_vsprintf','fn_snprintf','fn_vsnprintf','fn_scnprintf','fn_vscnprintf',
              'fn_hash_pointers_finalize','fn_ptr_to_hashval','g_no_hash_pointers','fn_k3_default_pointer','fn_k3_ptr_to_id','fn_vsscanf','fn_sscanf'}),
            ('lib','timerqueue',{'fn_k3_s54_compare','fn_rb_insert_color','fn_rb_erase','fn_rb_next'},
             {'fn_timerqueue_add','fn_timerqueue_del','fn_timerqueue_iterate_next'}),
            ('fs','seq_file',{'fn_k3_s54_combine','fn_k3_s54_compare',
                                 'fn_k3_num_to_str54','fn_k3_task_flags_clear'},
             {'fn_seq_file_init','fn_seq_read_iter','fn_seq_lseek','fn_seq_list_start'}),
            ('lib','radix-tree',{'fn_find_next_bit','fn_k3_flags_word_clear',
                                 'fn_call_rcu','fn___kmem_cache_create_args'},
             {'fn_radix_tree_init','fn_radix_tree_lookup','fn_idr_get_free'}),
            ('lib','maple_tree',{'fn_kmem_cache_alloc_noprof','fn_k3_flags_word_clear',
                                 'fn_call_rcu','fn___kmem_cache_create_args'},
             {'fn_maple_tree_init','fn_mtree_load','fn_mtree_store','fn_mas_walk'}),
            ('fs','dcache',{'fn_alloc_large_system_hash','fn_k3_flags_word_clear',
                             'fn_kmem_cache_alloc_lru_noprof','fn_preempt_disable','fn_preempt_enable'},
             {'fn_vfs_caches_init_early','fn_vfs_caches_init','fn_d_lookup'}),
            ('fs','inode',{'fn_k3_hash_word','fn_k3_s54_compare','fn_k3_flags_word_clear'},
             {'fn_inode_init','fn_inode_add_lru','fn_inode_init_owner'}),
            ('fs/ramfs','inode',{'fn_new_inode','fn_inode_init_owner','fn_get_tree_nodev'},
             {'fn_ramfs_get_inode','fn_ramfs_init_fs_context','fn_ramfs_kill_sb'}),
            ('fs/ramfs','file-nommu',{'fn_k3_s54_magnitude','fn_nommu_shrink_inode_mappings','fn_k3_get_order'},
             {'fn_ramfs_nommu_expand_for_mapping','g_ramfs_file_operations','g_ramfs_file_inode_operations'}),
            ('lib','debug_locks',{'fn_console_verbose','fn_arch_local_irq_save'},
             {'g_debug_locks','g_debug_locks_silent','fn_debug_locks_off'}),
            ('lib','hex_tables',set(),{'g_hex_asc','g_hex_asc_upper','fn_hex_to_bin'}),
            ('lib','hexdump',{'fn__printk','fn_hex_to_bin','g_hex_asc'},
             {'fn_hex2bin','fn_bin2hex','fn_hex_dump_to_buffer','fn_print_hex_dump'}),
            ('lib','seq_buf',{'fn_hex_dump_to_buffer','fn_vsnprintf','fn_seq_write','fn_mangle_path','g_hex_asc'},
             {'fn_seq_buf_printf','fn_seq_buf_puts','fn_seq_buf_putc','fn_seq_buf_putmem_hex','fn_seq_buf_hex_dump'}),
            ('lib','lockref',{'fn_preempt_disable','fn_preempt_enable'},
             {'fn_lockref_get','fn_lockref_put_or_lock','fn_lockref_get_not_dead'}),
            ('fs','filesystems',{'fn_synchronize_rcu','fn_strchr'},
             {'fn_register_filesystem','fn_get_fs_type','fn_list_bdev_fs_names'}),
            ('fs','mnt_idmapping',{'fn_k3_atomic_fetch_sub','fn_kmemdup_array'},
             {'fn_make_vfsuid','fn_make_vfsgid','g_nop_mnt_idmap'}),
            ('fs','fs_context',{'fn_get_filesystem','fn_deactivate_super'},
             {'fn_fs_context_for_mount','fn_put_fs_context','fn_logfc'}),
            ('fs','fs_parser',{'fn_kstrtouint','fn_kstrtoull','fn_logfc'},
             {'fn___fs_parse','fn_fs_param_is_u32','fn_fs_param_is_u64'}),
            ('fs','fsopen',{'fn_fdget','fn_anon_inode_getfd'},
             {'fn_sys_fsopen','fn_sys_fspick','fn_sys_fsconfig'}),
            ('drivers/base','dd',{'fn_async_synchronize_full','fn_k3_ktime_to_us','fn_k3_num_to_str54'},
             {'fn_driver_probe_done','fn_wait_for_device_probe'}),
            ('fs','kernel_read_file',{'fn_k3_s54_compare','fn_k3_task_flags_test','fn_kernel_read','fn_vmalloc_noprof'},
             {'fn_kernel_read_file','fn_kernel_read_file_from_fd','fn_kernel_read_file_from_path','fn_kernel_read_file_from_path_initns'}),
            ('fs','statfs',{'fn_k3_wire_get'},{'fn_sys_statfs','fn_sys_statfs64','fn_vfs_statfs','fn_sys_ustat'}),
            ('fs','stat',{'fn_k3_time_encode_le64','fn_k3_wire_put','fn_k3_u54_div_word'},
             {'fn_sys_statx','fn_vfs_getattr','fn_inode_get_bytes','fn_inode_set_bytes'}),
            ('fs','anon_inodes',{'fn_generic_fillattr','fn_alloc_anon_inode','fn_init_pseudo'},
             {'fn_anon_inode_getattr','fn_anon_inode_getfd','fn_anon_inode_getfile_fmode'}),
            ('fs','pipe',{'fn_arch_local_irq_save','fn_arch_local_irq_restore','fn_copy_page_from_iter'},
             {'fn_pipe_resize_ring','fn_round_pipe_size','fn_sys_pipe2','g_pipefifo_fops'}),
            ('arch/k3/kernel','stacktrace',{'fn_current_thread_info','fn__printk','fn_show_regs_print_info','g__stext','g__etext','g__sinittext','g__einittext'},
             {'fn_show_stack','fn_show_regs'}),
            ('fs','fs-writeback',{'fn_do_writepages','fn_filemap_fdatawait_range','fn_k3_flags_word_clear','g_global_wb_domain','g_jiffies'},
             {'fn___mark_inode_dirty','fn_sync_inode_metadata','fn_write_inode_now','fn_sync_inodes_sb','fn_wb_workfn'}),
            ('lib','iov_iter',{'fn_k3_s54_combine','fn_k3_u54_div_word','fn_raw_copy_to_user','fn_raw_copy_from_user',
                                'fn_get_user_pages_fast','fn_pin_user_pages_fast','fn_xas_load','fn_vmalloc_to_page'},
             {'fn__copy_to_iter','fn__copy_from_iter','fn_iov_iter_alignment','fn_iov_iter_extract_pages','fn_import_iovec'}),
            ('fs','select',{'fn_k3_timespec64_sub','fn_k3_wire_get','fn_k3_wire_put','fn_schedule_hrtimeout_range','fn_fdget','fn_fput',
                            'fn__copy_from_user','fn_raw_copy_to_user','fn_get_timespec64','fn_put_timespec64'},
             {'fn_sys_select','fn_sys_pselect6','fn_sys_poll','fn_sys_ppoll','fn_poll_select_set_timeout','fn_select_estimate_accuracy'}),
            ('fs','bad_inode',{'fn___remove_inode_hash','fn_k3_flags_word_clear','fn_simple_inode_init_ts','fn_unlock_new_inode'},
             {'fn_make_bad_inode','fn_is_bad_inode','fn_iget_failed'}),
            ('lib','argv_split',{'fn_kstrndup','fn_kfree','g__ctype'},{'fn_argv_split','fn_argv_free'}),
            ('lib','klist',{'fn_k3_atomic_try_cmpxchg','fn_schedule','fn_wake_up_process'},
             {'fn_klist_next','fn_klist_prev','fn_klist_del','fn_klist_node_attached'}),
            ('drivers/base','driver',{'fn_bus_add_driver','fn_bus_remove_driver','fn_driver_find'},
             {'fn_driver_register','fn_driver_create_file','fn_driver_remove_file','fn_driver_add_groups','fn_driver_remove_groups'}),
            ('drivers/base','firmware',{'fn_kobject_create_and_add'},{'fn_firmware_init','g_firmware_kobj'}),
            ('drivers/base','container',{'fn_subsys_system_register'},{'fn_container_dev_init','g_container_subsys'}),
            ('drivers/base','faux',{'fn_driver_register','fn_bus_register','fn_device_add'},
             {'fn_faux_bus_init','fn_faux_device_create','fn_faux_device_destroy'}),
            ('drivers/base','syscore',{'fn_mutex_lock','fn_mutex_unlock','fn__printk','g_initcall_debug'},
             {'fn_register_syscore','fn_unregister_syscore','fn_syscore_shutdown'}),
            ('drivers/base','bus',{'fn_klist_add_tail','fn_klist_node_attached','fn_device_attach'},
             {'fn_bus_to_subsys','fn_bus_register','fn_bus_notify','fn_bus_probe_device_deferred'}),
            ('drivers/base','class',{'fn_klist_next','fn_kobject_get','fn_kobject_put'},
             {'fn_class_register','fn_class_unregister','fn_class_find_device'}),
            ('drivers/base','component',{'fn_device_match_name','fn_devres_add','fn__dev_err'},
             {'fn_component_add','fn_component_del','fn_component_master_add_with_match'}),
            ('drivers/base','core',{'fn_k3_flags_word_clear','fn_klist_remove','fn_klist_del','fn__printk','fn_vprintk_emit'},
             {'fn_device_link_add','fn_device_links_driver_bound','fn_device_add','fn_device_del',
              'fn_device_shutdown','fn_dev_vprintk_emit','fn__dev_err','fn_dev_err_probe'}),
            ('fs','fs_pin',{'fn_schedule','fn_default_wake_function','fn___wake_up_locked'},
             {'fn_pin_insert','fn_pin_remove','fn_pin_kill','fn_mnt_pin_kill','fn_group_pin_kill'}),
            ('fs','utimes',{'fn_notify_change','fn_get_timespec64','fn_k3_flags_word_clear','fn_user_path_at'},
             {'fn_vfs_utimes','fn_do_utimes','fn_sys_utimensat'}),
            ('fs','stack',{'fn_arch_local_irq_save','fn_arch_local_irq_restore','fn_inode_set_ctime_to_ts'},
             {'fn_fsstack_copy_inode_size','fn_fsstack_copy_attr_all'}),
            ('fs','namespace',{'fn_k3_task_flags_test','fn_k3_wire_get','fn_k3_wire_put','fn_k3_s54_compare','fn_propagate_mnt'},
             {'fn_put_mnt_ns','fn_copy_mnt_ns','fn_mnt_init','fn_sys_statmount','fn_sys_listmount','g_init_mnt_ns'}),
            ('lib','scatterlist',{'fn_free_pages','fn_iov_iter_extract_pages','fn_unpin_user_page','fn_k3_s54_combine'},
             {'fn_sg_alloc_table','fn_sg_free_table','fn_sg_nents_for_len','fn_extract_iter_to_sg'}),
            ('fs','remap_range',{'fn_k3_s54_combine','fn_k3_s54_compare','fn_k3_wire_get','fn_k3_wire_put'},
             {'fn_vfs_clone_file_range','fn_vfs_dedupe_file_range','fn_vfs_dedupe_file_range_one'}),
            ('lib/math','gcd',set(),{'fn_gcd'}),
            ('lib/math','lcm',{'fn_gcd'},{'fn_lcm','fn_lcm_not_zero'}),
            ('lib/math','div64',{'fn_k3_u54_div_word','fn_k3_u54_muldiv'},
             {'fn_k3_iter_div_u54_rem','fn_k3_u54_muldiv_sat'}),
            ('lib','memweight',set(),{'fn_memweight'}),
            ('lib','objpool',{'fn_k3_flags_word_clear','fn_arch_local_irq_save',
                              'fn_arch_local_irq_restore','fn_kvfree','fn___vmalloc_node_noprof'},
             {'fn_objpool_init','fn_objpool_free','fn_objpool_drop','fn_objpool_fini'}),
            ('lib','clz_ctz',set(),{'fn___ctzsi2','fn___clzsi2','fn___ctzdi2','fn___clzdi2'}),
            ('lib','iomem_copy',{'fn_k3_ioread_word','fn_k3_iowrite_word'},
             {'fn_memset_io','fn_memcpy_toio','fn_memcpy_fromio'}),
            ('lib','iomap_copy',{'fn_k3_wire_get','fn_k3_wire_put','fn_readl','fn_writel'},
             {'fn___iowrite32_copy','fn___ioread32_copy','fn___iowrite64_copy'}),
            ('lib','earlycpio',{'fn_k3_align_up','fn_memcmp','fn_sized_strscpy','fn__printk'},{'fn_find_cpio_data'}),
            ('lib','base64',{'fn_strchr'},{'fn_base64_encode','fn_base64_decode'}),
            ('lib','uuid',{'fn_hex_to_bin','fn_k3_get_random_octets','g__ctype'},
             {'fn_uuid_is_valid','fn_guid_parse','fn_uuid_parse','fn_generate_random_uuid','fn_generate_random_guid'}),
            ('drivers/base','property',{'fn_k3_wire_get','fn_k3_size_mul_checked'},
             {'fn___dev_fwnode','fn_fwnode_handle_get','fn_fwnode_get_parent','fn_fwnode_get_next_parent','fn_fwnode_get_next_available_child_node'}),
            ('drivers/base','swnode',{'fn_k3_wire_get','fn___dev_fwnode','fn_fwnode_handle_get'},
             {'fn_software_node_notify','fn_software_node_notify_remove','fn_software_node_fwnode'}),
            ('lib','bitmap-str',{'fn_bitmap_zero','fn_bitmap_set','fn___set_bit','fn_hex_to_bin','fn_k3_size_add_checked'},
             {'fn_bitmap_parselist','fn_bitmap_parse','fn_bitmap_print_to_pagebuf','fn_bitmap_parselist_user'}),
            ('drivers/base','cpu',{'fn_bitmap_print_to_pagebuf','fn_subsys_system_register','fn_device_register'},
             {'fn_cpu_dev_init','fn_get_cpu_device','fn_cpu_device_create','fn_register_cpu'}),
            ('drivers/base','cacheinfo',{'fn___cpuhp_setup_state','fn_cpu_device_create','fn_get_cpu_device'},
             {'fn_get_cpu_cacheinfo','fn_fetch_cache_info','fn_detect_cache_attributes'}),
            ('drivers/base','platform',{'fn_k3_task_flags_copy','fn_irq_get_irq_data','fn_devm_ioremap_resource','fn_bus_register'},
             {'fn_platform_bus_init','fn_platform_get_resource','fn_platform_device_add_resources'}),
            ('lib','devres',{'fn_ioremap','fn_iounmap','fn___devm_request_region','fn___devm_release_region','fn_devres_add'},
             {'fn_devm_ioremap_resource','fn_devm_ioremap_resource_wc','fn_devm_iounmap'}),
            ('fs','pnode',{'fn_k3_flags_word_clear','fn_mnt_release_group_id','fn_copy_tree','g_mount_lock'},
             {'fn_propagate_mnt','fn_propagate_umount','fn_change_mnt_propagation','fn_bulk_make_private'}),
            ('fs','xattr',{'fn_k3_u54_muladd_shr','fn_k3_wire_get','fn_cap_inode_setxattr','fn_rb_erase','fn_rb_insert_color'},
             {'fn_sys_setxattrat','fn_sys_getxattrat','fn___vfs_getxattr','fn_simple_xattrs_init','fn_simple_xattr_set'}),
            ('lib','is_single_threaded',{'fn_k3_task_flags_test','g_k3_pf_masks','fn_k3_atomic_read'},
             {'fn_current_is_single_threaded'}),
            ('lib','bust_spinlocks',{'fn_console_unblank','fn_wake_up_klogd','g_oops_in_progress'},
             {'fn_bust_spinlocks'}),
            ('lib','sys_info',{'fn___show_mem','fn_show_state_filter','fn_sysrq_timer_list_show','fn_strsep'},
             {'fn_sys_info','fn_sys_info_parse_param'}),
            ('fs','sync',{'fn___filemap_fdatawrite_range','fn_file_fdatawait_range','fn_sync_inodes_sb','fn_k3_s54_combine'},
             {'fn_sync_filesystem','fn_vfs_fsync_range','fn_emergency_sync','fn_sys_sync','fn_sys_fsync','fn_sync_file_range'}),
            ('fs','splice',{'fn_import_iovec','fn_k3_s54_combine','fn_k3_task_flags_clear','fn_rw_verify_area','fn_pipe_double_lock'},
             {'fn_iter_file_splice_write','fn_copy_splice_read','fn_do_splice_direct','fn_splice_file_to_pipe',
              'fn_sys_vmsplice','fn_sys_splice','fn_sys_tee','g_page_cache_pipe_buf_ops'}),
            ('lib','xarray',{'fn_bitmap_empty','fn_find_next_bit','fn_k3_flags_word_clear','fn_radix_tree_node_rcu_free','g_radix_tree_node_cachep'},
             {'fn_xas_find','fn_xas_load','fn_xas_find_marked','fn___xas_next','fn___xas_prev','fn_xas_store','fn___xa_alloc_cyclic'}),
            ('fs','attr',{'fn_send_sig','fn_k3_s54_compare','fn_k3_s54_from_magnitude','fn_k3_flags_word_clear','fn_simple_setattr'},
             {'fn_notify_change','fn_inode_newsize_ok','fn_setattr_prepare','fn_setattr_copy','fn_setattr_should_drop_sgid'}),
            ('fs','readdir',{'fn_raw_copy_to_user','fn_k3_time_encode_le64','fn_k3_wire_get','fn_fdget_pos'},
             {'fn_iterate_dir','fn_sys_getdents','fn_sys_getdents64','fn_wrap_directory_iterator'}),
            ('fs','d_path',{'fn_copy_from_kernel_nofault','fn_vsnprintf','g_mount_lock','g_rename_lock'},
             {'fn_d_path','fn___d_path','fn_dynamic_dname','fn_sys_getcwd','fn_dentry_path_raw'}),
            ('lib','idr',{'fn_k3_wire_get','fn_k3_wire_put','fn_idr_get_free','fn_k3_flags_word_clear','fn_xas_store'},
             {'fn_idr_alloc','fn_idr_alloc_u32','fn_idr_alloc_cyclic','fn_ida_alloc_range','fn_ida_free'}),
            ('fs','file_attr',{'fn_filename_lookup','fn_inode_owner_or_capable','fn_k3_wire_get','fn_mnt_want_write_file'},
             {'fn_sys_file_getattr','fn_sys_file_setattr','fn_ioctl_getflags','fn_ioctl_setflags',
              'fn_ioctl_fsgetxattr','fn_ioctl_fssetxattr'}),
            ('lib','plist',{'fn_warn_slowpath_fmt'},{'fn_plist_add','fn_plist_del','fn_plist_requeue'}),
            ('fs','fcntl',{'fn_do_send_sig_info','fn_pipe_fcntl','fn_k3_task_flags_test','fn_set_close_on_exec',
                          'fn_k3_wire_get','fn_k3_wire_put','fn_inode_owner_or_capable'},
             {'fn_sys_fcntl','fn_sys_fcntl64','fn_send_sigio','fn_fasync_helper','fn_kill_fasync','fn_file_f_owner_release'}),
            ('fs','ioctl',{'fn_vfs_clone_file_range','fn_vfs_dedupe_file_range','fn_vfs_fallocate','fn_k3_s54_combine'},
             {'fn_fiemap_fill_next_extent','fn_fiemap_prep','fn_sys_ioctl'}),
            ('fs','fs_types',set(),{'fn_fs_umode_to_dtype','fn_fs_umode_to_ftype','fn_fs_ftype_to_dtype'}),
            ('fs','libfs',{'fn_k3_s54_combine','fn_k3_u54_div_word','fn_get_tree_nodev','fn_generic_fillattr'},
             {'fn_init_pseudo','fn_simple_statfs','fn_alloc_anon_inode','fn_dcache_readdir',
              'fn_simple_attr_read','fn_memory_read_from_buffer'}),
            ('fs','namei',{'fn___d_lookup_rcu','fn_hash_long','fn_k3_task_flags_set','fn_path_put'},
             {'fn_full_name_hash','fn_hashlen_string','fn_filename_lookup','fn_vfs_rename','fn_kern_path'}),
            ('fs','namei_access',{'fn_dput','fn_mntput','fn_make_vfsuid','fn_vfsgid_in_group_p'},
             {'fn_path_get','fn_path_put','fn_getname_kernel','fn_putname','fn_inode_permission'}),
            ('fs','nsfs',{'fn_kern_mount','fn_ns_tree_lookup_rcu','fn_k3_flags_word_clear',
                          'fn_get_sequential_mnt_ns'}, {'fn_nsfs_init','fn_open_namespace','fn_ns_match'}),
            ('fs','pidfs',{'fn_kern_mount','fn_k3_flags_word_clear','fn_rb_insert_color','fn_open_namespace'},
             {'fn_pidfs_init','fn_pidfs_add_pid','fn_pidfs_remove_pid','fn_pidfs_alloc_file','fn_pidfd_pid'}),
            ('fs','super',{'fn_hweight_long','fn_k3_flags_word_clear','fn_wake_up_var'},
             {'fn_reconfigure_super','fn_generic_shutdown_super','fn_vfs_get_tree'}),
            ('kernel/time','ntp',{'fn_k3_flags_word_clear','fn_k3_s54_divmod','fn_k3_u54_muldiv',
                                  'fn_kstrtoll','fn_ktime_get_ntp_seconds'},
             {'fn_ntp_init','fn_ntp_clear','fn_ntp_tick_length','fn_ntp_get_next_leap','fn_second_overflow',
              'fn_ntp_adjtimex'}),
            ('kernel/time','timekeeping',{'fn_ntp_init','fn_ntp_tick_length','fn_ntp_get_next_leap',
                                          'fn_clocksource_default_clock','fn_second_overflow','fn_k3_u54_muldiv'},
             {'fn_timekeeping_init','fn_timekeeping_notify','fn_update_wall_time','fn_do_settimeofday64',
              'fn_ktime_get_mono_fast_ns','fn_ktime_get_real_fast_ns','fn_do_adjtimex',
              'fn_random_get_entropy_fallback','g_timekeeper_data','g_timekeeping_suspended'}),
            ('arch/k3/lib','time_read',{'g_timekeeper_data','g_timekeeping_suspended','fn_warn_slowpath_fmt',
                                        'fn_k3_timespec64_add_ns','fn_k3_u54_muladd_shr_wrap','fn_k3_s54_combine'},
             {'fn_ktime_get_real_ts64','fn_ktime_get','fn_ktime_get_raw','fn_ktime_get_with_offset',
              'fn_ktime_get_coarse_with_offset','fn_ktime_mono_to_any','fn_ktime_get_resolution_ns',
              'fn___ktime_get_real_seconds','fn_ktime_get_snapshot','fn_get_device_system_crosststamp',
              'fn_ktime_real_to_base_clock','fn_ktime_get_ts64','fn_ktime_get_seconds','fn_ktime_get_real_seconds','fn_ktime_get_raw_ts64',
              'fn_getboottime64','fn_ktime_get_coarse_real_ts64','fn_ktime_get_coarse_real_ts64_mg',
              'fn_ktime_get_real_ts64_mg','fn_ktime_get_coarse_ts64','fn_ktime_get_update_offsets_now'}),
            ('kernel/time','clocksource',{'fn_timekeeping_notify','fn_clocksource_default_clock',
                                          'fn_clocks_calc_mult_shift','fn_k3_u54_divmod',
                                          'fn_k3_u54_muladd_shr','fn_k3_num_to_str54'},
             {'fn___clocksource_register_scale','fn_clocks_calc_max_nsecs','fn_clocksource_unregister'}),
            ('kernel/time','jiffies',{'g_jiffies','g_jiffies_64','fn_k3_u54_div_word','fn_calc_global_load',
                                      'fn___clocksource_register_scale'},
             {'fn_do_timer','fn_clocksource_default_clock','fn_get_jiffies_64','fn_register_refined_jiffies',
              'g_jiffies_lock','g_jiffies_seq'}),
            ('kernel/time','tick-common',{'fn_clockevents_program_event','fn_k3_s54_combine',
                                          'fn_update_process_times','fn_do_timer','g_jiffies_seq'},
             {'fn_tick_init','fn_tick_setup_periodic','fn_tick_handle_periodic'}),
            ('arch/k3/kernel','time',{'fn_arch_irqs_disabled','fn_k3_iowrite_word','fn_k3_ioread_word',
                                     'fn_request_threaded_irq','fn_clockevents_register_device','fn_panic'},
             {'fn_time_init'}),
            ('kernel/time','clockevents',{'fn_k3_u54_muladd_shr','fn_k3_u54_add','fn_k3_s54_magnitude',
                                           'fn_clocks_calc_mult_shift','fn_tick_check_new_device'},
             {'fn_clockevents_program_event','fn_clockevent_delta2ns','fn_clockevents_register_device'}),
            ('kernel/time','alarmtimer',{'fn_k3_u54_divmod','fn_hrtimer_setup','fn_k3_ktime_add_safe'},
             {'fn_alarm_forward','fn_alarm_forward_now','fn_alarm_start_relative'}),
            ('kernel/time','timecounter',{'fn_k3_u54_mul_wrap','fn_k3_u54_div_word'},
             {'fn_timecounter_init','fn_timecounter_read','fn_timecounter_cyc2time'}),
            ('kernel/time','timer_list',{'fn_k3_num_to_str54','fn_ktime_get','fn_vprintk','fn_seq_vprintf'},
             {'fn_sysrq_timer_list_show'}),
            ('kernel/time','timer',{'fn_find_next_bit','fn_hrtimer_run_queues',
                                    'fn_k3_flags_word_clear','g_jiffies'},
             {'fn_timer_init_key','fn_mod_timer','fn_timer_shutdown_sync','fn_timers_init'}),
            ('kernel/time','hrtimer',{'fn_k3_s54_compare','fn_k3_u54_divmod','fn_k3_u54_mul_wrap',
                                      'fn_k3_ktime_add_safe','fn_ktime_get_update_offsets_now',
                                      'fn_timerqueue_add','fn_timerqueue_del'},
             {'fn_hrtimer_forward','fn_hrtimer_start_range_ns','fn_hrtimers_init'}),
            ('kernel','iomem',{'fn_region_intersects','fn_ioremap','fn_iounmap','fn_devres_release'},
             {'fn_memremap','fn_memunmap','fn_devm_memremap','fn_devm_memunmap'}),
            ('kernel','irq_work',{'fn_k3_flags_word_clear','fn_k3_atomic_try_cmpxchg',
                                  'fn_k3_atomic_cmpxchg','fn_rcuwait_wake_up'},
             {'fn_irq_work_queue','fn_irq_work_run','fn_irq_work_single','fn_irq_work_tick'}),
            ('kernel','up',{'fn_arch_local_irq_save','fn_arch_local_irq_restore'},
             {'fn_smp_call_function_single','fn_smp_call_function_single_async','fn_on_each_cpu_cond_mask'}),
            ('mm','dmapool',{'fn_dma_alloc_attrs','fn_dma_free_attrs','fn_k3_flags_word_clear'},
             {'fn_dma_pool_alloc','fn_dma_pool_free','fn_dma_pool_create_node','fn_dma_pool_destroy'}),
            ('kernel/dma','mapping',{'fn_dma_direct_alloc','fn_dma_direct_free','fn_dma_direct_map_sg'},
             {'fn_dma_map_phys','fn_dma_map_page_attrs','fn_dma_unmap_phys',
              'fn_dma_alloc_attrs','fn_dma_free_attrs','fn_dma_addressing_limited'}),
            ('kernel/dma','direct',{'fn___alloc_pages_noprof','fn_sg_alloc_table','fn_k3_flags_word_clear'},
             {'fn_dma_direct_alloc','fn_dma_direct_free','fn_dma_direct_map_sg','fn_dma_coherent_ok',
              'fn_dma_direct_get_required_mask','fn_dma_direct_supported'}),
            ('fs','read_write',{'fn_k3_s54_combine','fn_k3_s54_compare','fn_k3_task_flags_test',
                                'fn_import_iovec','fn_do_splice_direct'},
             {'fn_vfs_llseek','fn_default_llseek','fn_generic_file_llseek_size','fn_generic_write_checks',
              'fn_vfs_copy_file_range','fn_sys_copy_file_range','fn_sys_llseek'}),
            ('kernel/time','time',{'fn_k3_u54_mul_wrap','fn_k3_time_decode_le64','fn_k3_ns_to_timespec64',
                                   'fn_k3_timespec64_add_safe','fn_ktime_get_real_ts64','fn_do_settimeofday64'},
             {'fn_mktime64','fn_get_timespec64','fn_put_timespec64','fn_get_old_timespec32',
              'fn_put_old_timespec32','fn_sys_gettimeofday','fn_sys_settimeofday'}),
            ('drivers/base','devres',{'fn_k3_size_add_checked','fn_kmalloc_size_roundup',
                                      'fn_kfree','fn_arch_local_irq_restore','fn_arch_local_irq_save'},
             {'fn___devres_alloc_node','fn_devres_free','fn_devres_add','fn_devres_release_all'}),
            ('lib','kobject',{'fn_kobject_uevent','fn_k3_atomic_try_cmpxchg','fn_kfree'},
             {'fn_kobject_init','fn_kobject_add','fn_kobject_get_path','fn_kobject_put'}),
            ('lib','kobject_uevent',{'fn_kobject_get_path','fn_k3_u54_add','fn_k3_u54_div_word'},
             {'fn_kobject_uevent','fn_kobject_uevent_env','fn_add_uevent_var','g_uevent_seqnum'}),
            ('drivers/base','init',{'fn_devices_init','fn_buses_init','fn_classes_init',
                                    'fn_bdi_init','g_noop_backing_dev_info'}, {'fn_driver_init'}),
            ('drivers/base','map',{'fn_mutex_lock','fn_mutex_unlock','fn_kfree'},
             {'fn_kobj_map','fn_kobj_unmap','fn_kobj_lookup','fn_kobj_map_init'}),
            ('security','commoncap',{'fn_bitmap_from_arr32','fn_k3_wire_get','fn_k3_wire_put',
                                     'fn_k3_task_flags_set','fn_commit_creds','fn___vfs_getxattr'},
             {'fn_cap_task_prctl','fn_cap_bprm_creds_from_file','fn_get_vfs_caps_from_disk','fn_cap_capable'}),
            ('fs','init',{'fn_get_unused_fd_flags','fn_fd_install','fn_inode_permission',
                          'fn_kern_path','fn_path_put','fn_vfs_getattr','fn_mnt_drop_write'},
             {'fn_init_dup','fn_init_eaccess','fn_init_stat','fn_init_umount','fn_init_chroot'}),
            ('fs','char_dev',{'fn_kobj_map','fn_kobj_lookup','fn_device_add','fn_device_del'},
             {'fn_cdev_add','fn_cdev_put','fn_cdev_del','fn_alloc_chrdev_region'}),
            ('fs','exec',{'fn_do_filp_open','fn_fput','fn_kernel_read','fn_getname_kernel',
                          'fn_putname','fn_k3_task_flags_clear','fn_k3_task_flags_test','fn_flush_thread'},
             {'fn_kernel_execve','fn_copy_string_kernel','fn_begin_new_exec','fn_sys_execve',
              'fn_sys_execveat','fn_path_noexec','fn_set_dumpable'}),
            ('init','calibrate',{'g_jiffies','g_loops_per_jiffy','fn_simple_strtoul','fn__printk'},
             {'fn_calibrate_delay','g_lpj_fine','g_preset_lpj'}),
            ('kernel','kthread',{'fn_kvasprintf','fn_kernel_thread','fn_current_thread_info'},
             {'fn_kthreadd','g_kthreadd_task','fn_kthread_create_on_node','fn_kthread_stop'}),
            ('mm','mmzone',{'g_contig_page_data'},
             {'fn_first_online_pgdat','fn_next_zone','fn___next_zones_zonelist','fn_lruvec_init'}),
            ('mm','interval_tree',{'fn___rb_erase_color','fn___rb_insert_augmented','fn_rb_next'},
             {'fn_vma_interval_tree_insert','fn_vma_interval_tree_remove','fn_vma_interval_tree_iter_first',
              'fn_vma_interval_tree_iter_next'}),
            ('lib','kasprintf',{'fn___kmalloc_node_track_caller_noprof','fn_vsnprintf'},
             {'fn_kasprintf','fn_kvasprintf','fn_kvasprintf_const'}),
            ('kernel/rcu','tiny',{'fn_open_softirq','fn_rcu_early_boot_tests','fn_raise_softirq_irqoff'},
             {'fn_rcu_init','fn_call_rcu','fn_rcu_qs','fn_synchronize_rcu','fn_poll_state_synchronize_rcu'}),
            ('kernel/rcu','sync',{'fn_synchronize_rcu','fn_rcu_barrier','fn_call_rcu'},
             {'fn_rcu_sync_enter','fn_rcu_sync_exit','fn_rcu_sync_dtor'}),
            ('kernel/rcu','update',{'fn_call_rcu','fn_complete'},
             {'fn_wakeme_after_rcu','fn_rcu_early_boot_tests','fn_get_completed_synchronize_rcu'}),
            ('kernel/rcu','srcutiny',{'fn_flush_work','fn_irq_work_queue'},
             {'fn_srcu_init','fn_call_srcu','fn_synchronize_srcu','fn_rcu_scheduler_starting'}),
            ('mm','nommu',{'fn_vma_state_init','fn_vm_area_alloc','fn_vm_area_free','fn_alloc_pages_exact_noprof'},
             {'fn_mmap_init','fn_do_mmap','fn_exit_mmap','fn_dup_mmap','fn_ksys_mmap_pgoff'}),
            ('mm','vma_init',{'fn___kmem_cache_create_args','fn_kmem_cache_free','fn_k3_task_flags_copy'},
             {'fn_vma_state_init','fn_vm_area_alloc','fn_vm_area_dup','fn_vm_area_free'}),
            ('kernel/irq','spurious',{'fn_handle_irq_event','fn_k3_atomic_inc_return','fn_irq_disable'},
             {'fn_note_interrupt','g_noirqdebug'}),
            ('kernel/irq','resend',{'fn_k3_flags_word_clear'},
             {'fn_irq_resend_init','fn_check_irq_resend','fn_clear_irq_resend'}),
            ('kernel/irq','devres',{'fn_request_threaded_irq','fn_free_irq','fn_devres_add'},
             {'fn_devm_request_threaded_irq','fn_devm_free_irq'}),
            ('kernel/irq','kexec',{'fn_irq_shutdown','fn_irq_to_desc'},{'fn_machine_kexec_mask_interrupts'}),
            ('mm','memblock',{'fn_memblock_free_pages','fn_k3_flags_word_clear','fn_memparse'},
             {'fn___next_mem_range','fn___next_mem_range_rev','fn_memblock_alloc_try_nid',
              'fn_memblock_free_all','fn_memblock_add','fn___memblock_reserve','g_memblock','g_contig_page_data'}),
            ('mm','debug',{'fn_snapshot_page','fn_dump_mapping','fn__printk'},
             {'fn_dump_page','g_pageflag_names','g_vmaflag_names','g_k3_vmaflag_high_names','g_gfpflag_names'}),
            ('mm','gup',{'fn_access_ok','fn_k3_u54_div_word','fn_k3_task_flags_test','fn_k3_s54_compare'},
             {'fn_get_user_pages','fn_pin_user_pages','fn_pin_user_pages_fast','fn_memfd_pin_folios'}),
            ('kernel/irq','manage',{'fn_k3_flags_word_clear','fn_k3_task_flags_test','fn_ffz'},
             {'fn_request_threaded_irq','fn_free_irq','fn_disable_irq','fn_enable_irq'}),
            ('mm','list_lru',{'fn_k3_atomic_long_inc','fn_k3_atomic_long_dec'},
             {'fn_list_lru_add','fn_list_lru_del','fn_list_lru_walk_one'}),
            ('mm','workingset',{'fn___list_lru_init','fn_k3_atomic_long_read'},
             {'fn_workingset_eviction','fn_workingset_refault','fn_workingset_test_recent'}),
            ('kernel/irq','handle',{'fn_add_interrupt_randomness','fn_k3_task_flags_test',
                                    'fn_k3_u54_div_word','fn_k3_u54_mul_wrap','fn_k3_num_to_str54'},
             {'fn_handle_irq_event','fn___irq_wake_thread','fn___handle_irq_event_percpu'}),
            ('mm','show_mem',{'fn__printk','fn_k3_atomic_long_read','fn_next_zone'},
             {'fn_si_mem_available','fn_si_meminfo','fn___show_mem','g__totalram_pages','g_totalreserve_pages'}),
            ('kernel/power','qos',{'fn_plist_add','fn_plist_del','fn_blocking_notifier_call_chain'},
             {'fn_pm_qos_read_value','fn_pm_qos_update_target','fn_pm_qos_update_flags',
              'fn_freq_qos_read_value','fn_freq_qos_update_request'}),
            ('kernel/locking','rwsem',{'fn_arch_local_irq_save','fn_arch_local_irq_restore',
                                       'fn_k3_atomic_long_try_cmpxchg','fn_k3_atomic_long_add_return'},
             {'fn___init_rwsem','fn_down_read','fn_up_read','fn_down_write','fn_up_write','fn_downgrade_write'}),
            ('kernel/locking','percpu-rwsem',{'fn_free_percpu','fn_finish_rcuwait','fn___wake_up'},
             {'fn___percpu_init_rwsem','fn___percpu_down_read','fn_percpu_down_write','fn_percpu_up_write'}),
            ('mm','percpu',{'fn_k3_ilog2','fn_k3_get_order','fn_k3_atomic_try_cmpxchg','fn_memblock_alloc_try_nid'},
             {'fn_pcpu_alloc_noprof','fn_free_percpu','fn_pcpu_setup_first_chunk','fn_setup_per_cpu_areas'}),
            ('mm','mm_init',{'fn___next_mem_range','fn_k3_u54_muldiv','fn_memblock_free_all','g_memblock','g___init_begin',
                             'g___init_end','g___bss_start','g___bss_stop','g__stext','g__etext'},
             {'fn_free_area_init','fn_alloc_large_system_hash','fn_mem_init','fn_mm_core_init','g_max_mapnr'}),
            ('mm','slab_common',{'fn_do_kmem_cache_create','fn_k3_flags_word_clear','fn_call_rcu'},
             {'fn___kmem_cache_create_args','fn_kmem_cache_destroy','fn_ksize','fn_kvfree_call_rcu','g_slab_mutex'}),
            ('kernel','reboot',{'fn_task_active_pid_ns','fn_k3_task_flags_set','fn_machine_restart'},
             {'fn_kernel_restart','fn_kernel_halt','fn_kernel_power_off','g_pm_power_off'}),
            ('kernel/sched','pelt',{'fn_k3_u54_div_word','fn_k3_u54_muldiv','g_sysctl_sched_features'},
             {'fn___update_load_avg_blocked_se','fn___update_load_avg_se','fn___update_load_avg_cfs_rq',
              'fn_update_rt_rq_load_avg','fn_update_dl_rq_load_avg'}),
            ('kernel/sched','features',set(),{'g_sysctl_sched_features'}),
            ('kernel/sched','yield',{'fn_schedule','fn_raw_spin_rq_lock_nested','fn_raw_spin_rq_unlock',
                                     'fn_preempt_disable','fn_preempt_enable','fn_arch_local_irq_disable',
                                     'fn_arch_local_irq_enable','g_runqueues'},
             {'fn_sys_sched_yield','fn_yield'}),
            ('kernel/locking','semaphore',{'fn_schedule_timeout','fn_wake_q_add','fn_wake_up_q'},
             {'fn_down','fn_down_interruptible','fn_down_killable','fn_down_trylock','fn_down_timeout','fn_up'}),
            ('mm','slub',{'fn___alloc_frozen_pages_noprof','fn_arch_local_irq_restore','fn_k3_flags_word_clear'},
             {'fn_kmem_cache_init','fn_kmem_cache_alloc_noprof','fn___kmalloc_cache_noprof',
              'fn___kmalloc_noprof','fn_do_kmem_cache_create','fn_kfree','fn_kmem_cache_free'}),
            ('kernel/sched','syscalls',{'fn_cap_task_setscheduler','fn_k3_wire_get','fn_k3_wire_put',
             'fn__copy_from_user','fn__copy_to_user','fn_sched_dl_overflow','fn_put_timespec64'},
             {'fn_sched_setattr','fn_sys_sched_setattr','fn_sys_sched_getattr','fn_set_user_nice',
              'fn_yield_to','fn_sys_sched_setaffinity','fn_sys_sched_getaffinity'}),
            ('kernel/sched','cputime',{'fn_k3_task_sched_runtime','fn_k3_cputime_adjust',
             'fn_arch_local_irq_save','fn_arch_local_irq_restore','g_kernel_cpustat','fn_k3_u54_muldiv'},
             {'fn_account_process_tick','fn_account_idle_ticks','fn_account_user_time','fn_account_guest_time',
              'fn_account_system_time','fn_account_idle_time','fn_thread_group_cputime','fn_task_cputime_adjusted'}),
            ('kernel/sched','cpudeadline',{'fn_k3_deadline_before','fn_kfree','fn_bitmap_and'},
             {'fn_cpudl_init','fn_cpudl_cleanup','fn_cpudl_set','fn_cpudl_clear','fn_cpudl_find'}),
            ('kernel/sched','build_utility',{'fn_k3_num_to_str54','fn_k3_u54_div_word','fn_arch_local_irq_restore'},
             {'fn_print_cfs_rq','fn_calc_load_n','fn___wake_up','fn_complete','fn_sched_init_domains'}),
            ('kernel/sched','runtime',{'fn_warn_slowpath_fmt','fn_k3_s54_combine'},
             {'fn_k3_update_se','fn_update_curr_common'}),
            ('kernel/sched','core',{'fn___switch_to','fn_update_rq_clock','g___sched_class_highest',
                                     'g___sched_class_lowest','g_dl_sched_class','g_fair_sched_class',
                                     'g_stop_sched_class','g_idle_sched_class','g_rt_sched_class'},
             {'fn_sched_init','fn_schedule','fn_schedule_idle','fn_try_to_wake_up'}),
            ('kernel/sched','wchan',{'g___sched_text_start','g___sched_text_end',
                                      'fn_arch_local_irq_disable','fn_arch_local_irq_enable'},
             {'fn_get_wchan','fn_in_sched_functions'}),
            ('mm','slab_large',{'fn___alloc_frozen_pages_noprof','fn_k3_get_order','fn_k3_flags_word_clear',
                                 'fn_dump_stack','fn__printk','g_vm_node_stat'},
             {'fn___kmalloc_large_noprof','fn___kmalloc_large_node_noprof','fn_kmalloc_fix_flags'}),
            ('kernel/sched','rq_lock',{'fn_preempt_disable','fn_preempt_enable'},
             {'g_runqueues','fn_raw_spin_rq_lock_nested','fn_raw_spin_rq_unlock','fn_raw_spin_rq_trylock'}),
            ('mm','vmstat',{'fn_alloc_workqueue_noprof','fn_k3_atomic_long_add'},
             {'fn_memmap_boot_pages_add','fn_memmap_pages_add','fn_init_mm_internals',
              'g_vm_zone_stat','g_vm_node_stat','g_mm_percpu_wq'}),
            ('kernel','groups',{'fn_commit_creds','fn_sort','fn_raw_copy_from_user','fn_raw_copy_to_user'},
             {'fn_groups_alloc','fn_groups_search','fn_sys_getgroups','fn_sys_setgroups'}),
            ('mm','util',{'fn_strnlen_user','fn_k3_signal_user_sp','fn_k3_get_random_below',
                          'fn_k3_s54_compare','fn_k3_s54_from_magnitude','fn_k3_task_flags_test'},
             {'fn_vm_mmap','fn_vm_commit_limit','fn_vm_memory_committed','fn_randomize_page',
              'fn___compat_vma_mmap_prepare','g_vm_committed_as'}),
            ('kernel','regset',{'fn__copy_to_user','fn_kvfree'},
             {'fn_regset_get','fn_regset_get_alloc','fn_copy_regset_to_user'}),
            ('kernel','ucount',{'fn_rcuref_get_slowpath','fn_rcuref_put_slowpath','fn_kvfree_call_rcu',
                                 'fn_hash_long','fn_k3_atomic_long_dec_if_positive'},
             {'fn_alloc_ucounts','fn_put_ucounts','fn_dec_ucount','g_init_ucounts'}),
            ('lib','rcuref',{'fn_warn_slowpath_fmt','fn_k3_atomic_try_cmpxchg'},
             {'fn_rcuref_get_slowpath','fn_rcuref_put_slowpath'}),
            ('kernel','async',{'fn_ktime_get','fn_queue_work_node','fn_alloc_workqueue_noprof'},
             {'fn_async_init','fn_async_synchronize_full','fn_async_schedule_node_domain'}),
            ('kernel','smpboot',{'fn_kthread_create_on_cpu','fn_kthread_park'},
             {'fn_smpboot_create_threads','fn_smpboot_register_percpu_thread'}),
            ('mm','vmscan',{'fn_k3_u54_muldiv','fn_k3_u54_div_round','fn_k3_task_flags_test2','fn_shrink_slab'},
             {'fn_try_to_free_pages','fn_kswapd_run','fn_user_proactive_reclaim','fn_wakeup_kswapd'}),
            ('mm','shrinker',{'fn_k3_u54_muldiv','fn_k3_u54_add','fn_k3_flags_word_clear','fn_call_rcu'},
             {'fn_shrink_slab','fn_shrinker_alloc','fn_shrinker_register','fn_shrinker_free'}),
            ('kernel','notifier',{'fn_synchronize_rcu','fn_synchronize_srcu','fn_arch_local_irq_save'},
             {'fn_atomic_notifier_call_chain','fn_blocking_notifier_call_chain_robust','fn_notify_die'}),
            ('kernel','ksysfs',{'fn_kobject_create_and_add','g___start_notes','g___stop_notes'},
             {'g_kernel_kobj'}),
            ('kernel','params',{'fn_k3_num_to_str54','fn_kstrtoull','fn_kstrtouint','fn_kstrtoint'},
             {'fn_parse_args','fn_param_set_ullong','fn_param_get_ullong','g_param_ops_ullong'}),
            ('kernel','task_work',{'fn_k3_task_flags_test','fn_irq_work_queue','fn_kick_process'},
             {'fn_task_work_add','fn_task_work_run','fn_task_work_cancel'}),
            ('kernel','extable',{'fn_sort_extable','fn_search_extable','g___start___ex_table','g___stop___ex_table'},
             {'fn_sort_main_extable','fn_search_exception_tables'}),
            ('lib','extable',{'fn_sort','fn_bsearch'},{'fn_sort_extable','fn_search_extable'}),
            ('lib','sort',{'fn___cond_resched'},
             {'fn_sort','fn_sort_r','fn_sort_nonatomic','fn_sort_r_nonatomic'}),
            ('kernel','workqueue',{'fn_hash_long','fn_k3_hash_word','fn_k3_u54_div_word',
                                   'fn_kthread_create_on_node','fn_kthread_stop'},
             {'fn_queue_work_on','fn_workqueue_init','fn_workqueue_init_early','g_system_wq'}),
            ('mm','truncate',{'fn___filemap_get_folio','fn_k3_s54_combine','fn___folio_put'},
             {'fn_truncate_inode_pages_range','fn_truncate_setsize','fn_invalidate_inode_pages2_range'}),
            ('mm','swap',{'fn_free_frozen_pages','fn_k3_task_flags_test','fn_k3_task_flags_copy'},
             {'fn_swap_setup','fn_folio_add_lru_vma','fn___folio_put','fn_lru_add_drain'}),
            ('lib','refcount',{'fn_warn_slowpath_fmt','fn_k3_atomic_try_cmpxchg'},
             {'fn_refcount_warn_saturate','fn_refcount_dec_not_one'}),
            ('lib','dump_stack',{'fn__printk','fn_show_stack','fn_panic_on_this_cpu'},
             {'fn_dump_stack','fn_dump_stack_lvl'}),
            ('kernel/printk','printk_safe',{'fn_vprintk_default','fn_nmi_count','fn_k3_atomic_inc'},
             {'fn_vprintk','fn___printk_safe_enter','fn___printk_safe_exit'})):
            obj=build_unit(directory,unit)
            if unit=='argv_split':
                # Reuse Kbuild's real includes without replacing the object's dependency file.
                saved=(out/'lib/.argv_split.o.cmd').read_text().splitlines()[0]
                argv=shlex.split(saved.split(':=',1)[1])
                cpp=[arg for arg in argv[:argv.index('-c')] if not arg.startswith('-Wp,-MMD,')]
                for modules in (False,True):
                    result=run([*cpp,*(['-DCONFIG_MODULES=1'] if modules else []),
                                '-E','-P',source/'lib/argv_split.c'],'exports-'+str(modules))
                    if result.stdout.count('.export_symbol')!=(2 if modules else 0):
                        raise ValueError('unexpected T27 export selection')
            requires(obj,deps)
            if directory=='fs' and unit=='init':
                if any(r['symbol']=='fn_k3_wire_put' for r in obj['relocations']):
                    raise ValueError('init_stat must pass a native request mask to vfs_getattr')
            if unit=='slub' and 'CONFIG_DEBUG_PAGEALLOC=y' not in (out/'.config').read_text().splitlines():
                if any(r['symbol']=='g__debug_pagealloc_enabled' for r in obj['relocations']):
                    raise ValueError('SLUB references an unavailable debug_page_alloc.o key')
            if directory=='kernel/dma':
                disabled=('fn_iommu_dma_', 'fn___swiotlb_', 'fn_arch_dma_alloc', 'fn_arch_dma_free')
                if any(r['symbol'].startswith(disabled) for r in obj['relocations']):
                    raise ValueError('disabled DMA backend reference in '+unit)
            if unit=='yield':
                addresses={sym['name']:sym['offset'] for sym in obj['symbols'] if sym['global']}
                if 'fn_sys_sched_yield' in obj.get('weak',()) or not any(
                        sec['name']=='.sched.text' and
                        sec['offset']<=addresses['fn_yield']<sec['offset']+sec['size']
                        for sec in obj['sections']):
                    raise ValueError('lost strong sched_yield or scheduler text placement')
            if unit=='reboot' and 'g_pm_power_off' not in obj.get('weak',()):
                raise ValueError('legacy power-off callback lost weak binding')
            if not providers <= {s['name'] for s in obj['symbols'] if s['global']}:
                raise ValueError('missing providers in '+unit)
        if 'CONFIG_POSIX_TIMERS=y' not in (out/'.config').read_text().splitlines():
            clocks=build_unit('kernel/time','posix-stubs')
            requires(clocks,{'fn_hrtimer_nanosleep','fn_get_timespec64','fn_put_timespec64','fn_ktime_get_ts64'})
            if not {'fn_sys_clock_gettime','fn_sys_clock_getres','fn_sys_clock_settime','fn_sys_clock_nanosleep'} \
                    <= {s['name'] for s in clocks['symbols'] if s['global']}:
                raise ValueError('missing basic clock syscalls')
        if 'CONFIG_SHMEM=y' not in (out/'.config').read_text().splitlines():
            tiny=build_unit('mm','shmem')
            requires(tiny,{'fn_ramfs_get_inode','fn_truncate_inode_pages_range','fn_ramfs_init_fs_context'})
            if not {'fn_shmem_init','fn_shmem_zero_setup','fn_shmem_file_setup'} <= {
                    s['name'] for s in tiny['symbols'] if s['global']}:
                raise ValueError('missing tiny shmem entry points')
        sys_unit=build_unit('kernel','sys')
        requires(sys_unit,{'fn_k3_u54_add','fn_k3_wire_get','fn_k3_wire_put',
                           'fn_strncpy_from_user','fn_k3_task_flags_assign','fn_k3_task_flags_copy'})
        if not {'fn_sys_prctl','fn_sys_prlimit64','fn_getrusage','fn_sys_sysinfo'} <= {
                s['name'] for s in sys_unit['symbols'] if s['global']}:
            raise ValueError('missing process control providers')
        ra=build_unit('mm','readahead')
        requires(ra,{'fn_fdget','fn_vfs_fadvise','fn_k3_s54_combine','fn_k3_s54_from_magnitude'})
        if not {'fn_file_ra_state_init','fn_page_cache_sync_ra','fn_page_cache_async_ra',
                'fn_sys_readahead','fn_force_page_cache_ra'} <= {
                s['name'] for s in ra['symbols'] if s['global']}:
            raise ValueError('missing readahead providers')
        wb=build_unit('mm','page-writeback')
        requires(wb,{'fn_k3_u54_muldiv','fn_k3_u54_muladd_shr','fn_k3_u54_div_word',
                     'fn_k3_task_flags_test','g_bdi_lock','fn_fprop_fraction_percpu','fn___fprop_add_percpu_max'})
        if not {'fn_page_writeback_init','fn_balance_dirty_pages_ratelimited',
                'fn___folio_end_writeback'} <= {s['name'] for s in wb['symbols'] if s['global']}:
            raise ValueError('missing writeback providers')
        bdi=build_unit('mm','backing-dev')
        requires(bdi,{'fn_k3_num_to_str54','fn_kstrtoull','fn_bdi_set_max_bytes',
                      'fn_bdi_get_min_bytes'})
        if not {'fn_bdi_get_by_id','fn_bdi_register','g_bdi_lock','g_bdi_wq'} <= {
                s['name'] for s in bdi['symbols'] if s['global']}:
            raise ValueError('missing backing device providers')
        umh=build_unit('kernel','umh')
        requires(umh,{'fn_kernel_execve','fn_user_mode_thread','fn_queue_work_on',
                      'fn_wait_for_completion_state','fn_kernel_wait'})
        if not {'fn___usermodehelper_set_disable_depth','fn_call_usermodehelper_exec',
                'fn___usermodehelper_disable'} <= {s['name'] for s in umh['symbols'] if s['global']}:
            raise ValueError('missing usermode helper providers')
        ptrace=build_unit('kernel','ptrace')
        requires(ptrace,{'fn_mutex_lock_interruptible','fn_mutex_unlock','fn_arch_ptrace',
                         'fn_k3_task_flags_test','fn_k3_flags_word_clear','fn_k3_wire_get'})
        if not {'fn_sys_ptrace','fn_ptrace_request','fn_ptrace_may_access',
                'fn_exit_ptrace'} <= {s['name'] for s in ptrace['symbols'] if s['global']}:
            raise ValueError('missing ptrace providers')
        compat=build_unit('mm','folio-compat')
        requires(compat,{'fn_folio_unlock','fn_folio_wait_writeback','fn_folio_mark_dirty',
                         'fn_filemap_add_folio','fn___filemap_get_folio','fn_IS_ERR'})
        if not {'fn_unlock_page','fn_wait_on_page_writeback','fn_set_page_dirty',
                'fn_add_to_page_cache_lru','fn_pagecache_get_page'} <= {
                s['name'] for s in compat['symbols'] if s['global']}:
            raise ValueError('missing upstream page-to-folio wrappers')
        access=build_unit('mm','maccess')
        requires(access,{'fn_k3_guarded_store','fn_k3t_translate','fn_k3_bound_user_asid',
                         'fn_arch_local_irq_save','fn_arch_local_irq_restore'})
        providers={s['name'] for s in access['symbols'] if s['global']}
        for name in ('copy_from_kernel','copy_to_kernel','strncpy_from_kernel',
                     'copy_from_user','copy_to_user','strncpy_from_user','strnlen_user'):
            if 'fn_'+name+'_nofault' not in providers:
                raise ValueError('missing nofault provider: '+name)
    nofault_source=work/'nofault-entry.s'
    nofault_source.write_text(""".global _start
.extern kernel_trap_entry
.extern fn_k3_nofault
_start:
li r7,#2000000
li r0,kernel_trap_entry
setvec r0
call fn_k3_nofault
halt
""")
    for name,src,sp in [('irq-ops',irq_source,2000000),
                        ('nofault',nofault_source,2000000),
                        ('signal-roundtrip',ROOT/'tests/linux/k3-signal-roundtrip.s',4785156)]:
        stem='k3-'+name
        (source/'arch/k3/lib'/(stem+'.c')).write_bytes((ROOT/'tests/linux'/(stem+'.c')).read_bytes())
        build_unit('arch/k3/lib',stem)
        vector=work/(stem+'-start.o')
        run([asm,'-r',src,'-o',vector],stem+'-start')
        inputs=[vector,out/'arch/k3/lib'/(stem+'.o'),*native]
        if name=='signal-roundtrip':
            inputs.append(out/'arch/k3/kernel/signal.o')
        extra.append((stem,inputs,sp))
    # Keep independent VFS checks in a separate image within the K3B word limit.
    # Run the same open flag object used by fs/open.o, with its real wire codecs.
    policy=build_unit('fs','open_flags')
    requires(policy,{'fn_k3_wire_get','fn_k3_wire_put'})
    if 'CONFIG_MODULES=y' not in (out/'.config').read_text().splitlines():
        if report['rng_upstream_provider']['exit'] or not adapter.get('provider_object_included'):
            raise ValueError('upstream random.o missing from the native RNG link probe')
        provider=read_object(out/'drivers/char/random.o')
        requires(provider,{'fn_chacha_block_generic','fn_blake2s_update','fn_blake2s_final',
                           'fn_random_get_entropy_fallback','fn_ktime_get_seconds'})
        api={'fn_k3_get_random_octets','fn_wait_for_random_bytes','fn_add_interrupt_randomness',
             'fn_sys_getrandom','fn_random_init_early','fn_random_init','g_random_fops','g_urandom_fops'}
        exported={sym['name'] for sym in provider['symbols'] if sym['global']}
        if api-exported or 'fn_get_random_bytes' in exported:
            raise ValueError('incorrect native RNG provider boundary')
        build_unit('lib/crypto','blake2s')
        build_unit('lib/crypto','chacha-block-generic')
        for stem in ('k3-blake2s','k3-irq-pool','k3-chacha'):
            unit=stem+'-ops'
            (source/'arch/k3/lib'/(unit+'.c')).write_bytes((ROOT/'tests/linux'/(unit+'.c')).read_bytes())
            build_unit('arch/k3/lib',unit)
            crypto='chacha-block-generic.o' if stem=='k3-chacha' else 'blake2s.o'
            extra.append((stem,[start,out/'arch/k3/lib'/(unit+'.o'),out/'lib/crypto'/crypto,*native],2000000))
    (source/'arch/k3/lib/k3-pelt-ops.c').write_bytes((ROOT/'tests/linux/k3-pelt-ops.c').read_bytes())
    build_unit('arch/k3/lib','k3-pelt-ops')
    if 'CONFIG_MODULES=y' in (out/'.config').read_text().splitlines():
        build_unit('kernel/sched','features')
        build_unit('kernel/sched','pelt')
    extra.append(('k3-pelt',[start,out/'arch/k3/lib/k3-pelt-ops.o',out/'kernel/sched/pelt.o',
                             out/'kernel/sched/features.o',*native],2000000))
    (source/'arch/k3/lib/k3-wchan-ops.c').write_bytes((ROOT/'tests/linux/k3-wchan-ops.c').read_bytes())
    build_unit('arch/k3/lib','k3-wchan-ops')
    if 'CONFIG_MODULES=y' in (out/'.config').read_text().splitlines():
        build_unit('kernel/sched','wchan')
    extra.append(('k3-wchan',[start,out/'arch/k3/lib/k3-wchan-ops.o',out/'kernel/sched/wchan.o',*native],2000000))
    (source/'arch/k3/lib/k3-rq-lock-ops.c').write_bytes((ROOT/'tests/linux/k3-rq-lock-ops.c').read_bytes())
    build_unit('arch/k3/lib','k3-rq-lock-ops')
    if 'CONFIG_MODULES=y' in (out/'.config').read_text().splitlines():
        build_unit('kernel/sched','rq_lock')
    extra.append(('k3-rq-lock',[start,out/'arch/k3/lib/k3-rq-lock-ops.o',out/'kernel/sched/rq_lock.o',*native],2000000))
    (source/'arch/k3/lib/k3-ucount-ops.c').write_bytes((ROOT/'tests/linux/k3-ucount-ops.c').read_bytes())
    build_unit('arch/k3/lib','k3-ucount-ops')
    extra.append(('k3-ucount',[start,out/'arch/k3/lib/k3-ucount-ops.o',*native],2000000))
    (source/'arch/k3/lib/k3-open-ops.c').write_bytes((ROOT/'tests/linux/k3-open-ops.c').read_bytes())
    build_unit('arch/k3/lib','k3-open-ops')
    extra.append(('k3-open',[start,out/'arch/k3/lib/k3-open-ops.o',out/'fs/open_flags.o',*native],2000000))
    # Keep the scheduler vectors separate from the VFS instruction budget.
    deadline=[]
    for stem in ('k3-dl-params-ops','k3-dl-account-ops'):
        (source/'arch/k3/lib'/(stem+'.c')).write_bytes((ROOT/'tests/linux'/(stem+'.c')).read_bytes())
        build_unit('arch/k3/lib',stem)
        deadline.append(out/'arch/k3/lib'/(stem+'.o'))
    (source/'arch/k3/lib/k3-dl.c').write_text('''int k3_dl_params_ops(void);
int k3_dl_account_ops(void);
int main(void)
{
    int result = k3_dl_params_ops();
    if (result) return -result;
    result = k3_dl_account_ops();
    return result ? -result : 42;
}
''')
    build_unit('arch/k3/lib','k3-dl')
    extra.append(('k3-dl',[start,out/'arch/k3/lib/k3-dl.o',*deadline,*native],2000000))
    units=('offset','exec','nommu','epoll','inet','seq','tlb','sched-clock','bvec','switch-count','iov','irq-work','syscall','pagemap','frequency','printk','irqd','clocksource','devkmsg','irq-settings','boot-sync','nbcon','mman','cell','sched-capacity','bio','ptrace','writeback','readahead','sys','swap','truncate','hash','wq','bsearch','params','reclaim','scan','async')
    imports=[]
    body=[]
    build_unit('lib','ctype')
    user_string=build_unit('lib','strncpy_from_user')
    requires(user_string,{'fn_raw_copy_from_user'})
    user_length=build_unit('lib','strnlen_user')
    requires(user_length,{'fn_raw_copy_from_user'})
    build_unit('lib','bsearch')
    linked=[out/'lib/bsearch.o',out/'lib/ctype.o',out/'lib/strncpy_from_user.o',out/'lib/strnlen_user.o']
    for i,unit in enumerate(units,171):
        stem='k3-'+unit+'-ops'
        (source/'arch/k3/lib'/(stem+'.c')).write_bytes((ROOT/'tests/linux'/(stem+'.c')).read_bytes())
        build_unit('arch/k3/lib',stem)
        linked.append(out/'arch/k3/lib'/(stem+'.o'))
        fn=stem.replace('-','_')
        imports.append('int '+fn+'(void);')
        body.append(f'if ({fn}()) return -{i};')
    (source/'arch/k3/lib/k3-vfs.c').write_text('\n'.join(imports+['int main(void) {']+body+['return 42; }']))
    build_unit('arch/k3/lib','k3-vfs')
    extra.append(('k3-vfs',[start,out/'arch/k3/lib/k3-vfs.o',*linked,*native],2000000))
    executions=[]
    for address in [1000000,M+1000]:
        for stem,inputs,sp in extra:
            executable=work/(stem+'.k3b')
            fault=stem=='k3-nofault'
            link_map=work/(stem+'-'+str(address)+'.json')
            run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,'--base',address,
                 *(['--map',link_map] if fault else []),*inputs,'-o',executable],stem+'-link-'+str(address))
            result=run([vm,'--control','--stack','2000000','-s','100000000','-d',
                        *(['-t'] if fault else []),executable],
                       stem+'-run-'+str(address))
            if fault:
                check_store_fixup(result.stderr,json.loads(link_map.read_text()),
                                  read_object(out/'arch/k3/kernel/entry.o'))
            if ('r0 = 42\n' not in result.stdout or f'r7 = {sp}\n' not in result.stdout
                    or 'status=halted' not in result.stdout):
                raise ValueError(stem+' frame/return failure: '+result.stdout)
        trap=work/'trap.k3b'
        run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,'--base',address,
             trap_start,out/'arch/k3/kernel/entry.o','-o',trap],'trap-link-'+str(address))
        result=run([vm,'--control','--stack','2000000','-s','1000','-d',trap],'trap-run-'+str(address))
        if any(f'r{i} = {v}\n' not in result.stdout for i,v in enumerate([42,11,12,13,14,0,16,2000000])):
            raise ValueError('trap frame or ERET mismatch: '+result.stdout)
        image=work/'guest.k3b';run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,'--base',address,start,*objects,'-o',image],'guest-link-'+str(address))
        r=run([vm,'--control','--stack','2000000','-s','100000000','-d',image],'guest-run-'+str(address))
        if 'r0 = 42\n' not in r.stdout or 'r7 = 2000000\n' not in r.stdout:raise ValueError('native guest result/frame mismatch: '+r.stdout)
        uart=work/'uart.k3b'
        run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,'--base',address,start,*uart_objects,'-o',uart],'uart-link-'+str(address))
        output=subprocess.run([vm,'--control','--stack','2000000','-s','100000000','-d',uart],cwd=out,capture_output=True,timeout=180)
        (work/('uart-run-'+str(address)+'.log')).write_bytes(output.stdout+output.stderr)
        if output.returncode or not output.stdout.startswith(b'a\x00\xff??zr0 = 42\n') or b'r7 = 2000000\n' not in output.stdout:
            raise ValueError('counted UART write or stack restoration failed')
        executions.append({'base':address,'exit':0,'uart_verified':True,'kernel_trap_verified':True,'irq_observer_verified':True,'user_signal_frame_verified':True})
    result={'full_prepare_complete':report['full_prepare_complete'],'full_prepare_exit':report['stages'][1]['exit'],'bounds':bounds,'offsets':offsets,'native_kernel_object_count':sum(len(s['objects']) for s in report['kernel_objects']),'atomic_oracle_pairs':len(pairs),'native_task_flags_verified':True,'native_task_reporting_component_verified':True,'full_task_struct_layout_verified':True,'rq_offsets':rq_offsets,'native_prandom_record_step_verified':True,'native_random_rejection_math_verified':True,'rng_adapter_compile_exit':adapter['exit'],'rng_provider_integrated':False,'native_word_pointer_exchange_verified':True,'native_call_irq_constants_compile_checked':True,'irq_work_runtime_verified':False,'native_bitmap_operations_verified':True,'native_bitmap_scans_verified':True,'native_perf_wire_verified':True,'native_allocation_metadata_verified':True,'native_mmio_page_irq_verified':True,'native_alignment_size_swab_verified':True,'native_wide_division_verified':True,'native_signal_layouts_verified':True,'native_signal_ops_verified':True,'native_cap_ops_verified':True,'native_vtime_flags_verified':True,'native_xarray_entries_verified':True,'native_folio_unlock_verified':True,'native_work_metadata_verified':True,'native_device_numbers_verified':True,'native_address_ops_verified':True,'setup_object_verified':True,'native_user_copy_permissions_verified':True,'executions':executions,'is_linux_boot':False}
    (work/'verified-stages.json').write_text(json.dumps(result,indent=2)+'\n')
    print('Actual upstream bounds and native offsets verified; '+str(result['native_kernel_object_count'])+' configured Kbuild objects including lib/kstrtox.o, 49 atomic oracle pairs, native perf/allocator/MMIO/page/IRQ/codec and division/signal/uaccess checks, two guest executions passed; full prepare exit '+str(result['full_prepare_exit']))
    return 0
if __name__=='__main__':
    try:sys.exit(main())
    except (OSError,ValueError,subprocess.SubprocessError) as error:print(error,file=sys.stderr);sys.exit(1)
