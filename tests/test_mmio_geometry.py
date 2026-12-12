#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Execute native MMIO maps, ternary geometry and numeric IRQ contexts."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
R=3**27;M=(R-1)//2
class MMIOGeometry(unittest.TestCase):
    def run_tool(self,args,good=True):
        result=subprocess.run(list(map(str,args)),text=True,capture_output=True,timeout=180)
        self.assertEqual(result.returncode==0,good,(args,result.stdout,result.stderr));return result
    def execute(self,text,good=True,extra='',count=True):
        with tempfile.TemporaryDirectory(prefix='k3-mmio-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text(text)
            units=[source]+[ROOT/'linux/arch/k3/lib'/name for name in ['mmio.c','swab_native.c','size_native.c','pgtable_native.c','page_linux.c','preempt.c','irqflags.c','bitops.c']]+[ROOT/'linux/native/lib'/name for name in ['control.c','atomic.c']]
            objects=[]
            for index,unit in enumerate(units):
                obj=work/f'unit{index}.o'
                self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',*(['-DCONFIG_PREEMPT_COUNT=1'] if count else []),'-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n'+extra)
            start=work/'start.o';self.run_tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'image.k3b';self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                result=self.run_tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
                else:self.assertEqual(result.returncode,2);self.assertIn('reason=explicit',result.stdout)
    def test_real_sparse_aliases_width_boundaries_and_reclamation(self):
        self.execute('''#include <asm/io.h>
#include <k3/control.h>
#include <asm/irqflags.h>
int main(void){arch_local_irq_disable();void *warm=ioremap(7625597484258UL,729);if(!warm)return -1;iounmap(warm);
int frames=k3t_read(24);int *p=ioremap(7625597484258UL,729);if(!p || k3t_read(24)!=frames || (unsigned long)p==7625597484258UL)return -2;
k3_iowrite_word(-3812798742493,p);if(k3_ioread_word(p)!=-3812798742493)return -3;
writeb(255,p+1);writew(65535,p+2);writel(4294967295UL,p+3);
if(readb(p+1)!=255 || readw(p+2)!=65535 || readl(p+3)!=4294967295UL)return -4;
int *alias=ioremap(7625597484986UL,1);if(!alias)return -5;k3_iowrite_word(42,alias);if(k3_ioread_word(p+728)!=42)return -6;
iounmap(p);if(k3_ioread_word(alias)!=42)return -7;iounmap(alias);if(k3t_read(24)!=frames || !arch_irqs_disabled())return -8;
if(ioremap(7625597484986UL,2) || ioremap(1,0) || ioremap(0,6562))return -9;return 42;}
''')
    def test_collision_rollback_pool_exhaustion_permissions_and_irq_restore(self):
        self.execute('''#include <asm/io.h>
#include <asm/vmalloc.h>
#include <asm/irqflags.h>
#include <k3/control.h>
int main(void){arch_local_irq_disable();if(!k3t_map(0,387421218,14348907,3))return -1;
void *p=ioremap(7625597483529UL,1458);if((unsigned long)p!=387427050UL)return -2;
int pa=0;if(k3t_translate(0,387420489,1,&pa) || !k3t_translate(0,387421218,1,&pa) || pa!=14348907)return -3;
iounmap(p);if(!k3t_unmap(0,387421218))return -4;
void *maps[9];int i=0;arch_local_irq_enable();while(i<9){maps[i]=ioremap(7625597484258UL,729);if(!maps[i] || arch_irqs_disabled())return -5;
if((unsigned long)maps[i]!=IOREMAP_START+i*6561UL || IOREMAP_END!=387479538UL)return -9;
if(!k3t_translate(0,(int)maps[i],3,&pa) || k3t_translate(0,(int)maps[i],4,&pa) || k3t_translate(0,(int)maps[i],9,&pa))return -6;i++;}
if(ioremap(0,1) || arch_irqs_disabled())return -7;i=0;while(i<9){iounmap(maps[i]);i++;}
p=ioremap(0,1);if(!p)return -8;iounmap(p);return 42;}
''')
    def test_real_device_alias_and_hardware_pending_decode(self):
        self.execute('''#include <asm/io.h>
#include <asm/irq.h>
#include <asm/irqflags.h>
int main(void){arch_local_irq_disable();int *device=ioremap(6000,19);if(!device)return -1;
k3_iowrite_word(-3812798742493,device+12);if(k3_ioread_word(device+12)!=-3812798742493)return -2;
writel(4,device+7);if(k3_irq_pending()!=1)return -3;writel(2,device+7);if(k3_irq_pending()!=0)return -4;iounmap(device);
unsigned int mask=0;while(mask<256){int bits=mask;int expected=0,place=1,j=0;while(j<8){if(bits%2)expected+=place;bits/=2;place*=3;j++;}if(k3_irq_decode_pending(mask)!=expected)return -5;mask++;}return 42;}
''')
    def test_page_geometry_against_arbitrary_precision_oracle(self):
        rng=random.Random(72927);values=[1,728,729,730,2187,2188,32805,M,R-729,R-1]+[rng.randrange(1,R) for _ in range(40)]
        code='#include <asm/page.h>\n_Static_assert(get_order(32805UL)==4,"ternary allocation order");\nint main(void){unsigned long n=0;'
        for n in values:
            pages=(n+728)//729;order=0;capacity=1
            while capacity<pages:capacity*=3;order+=1
            code+=f'n={n}UL;if(K3_PAGE_DOWN(n)!={n//729*729}UL || get_order(n)!={order} || K3_CONST_PAGE_ORDER({n}UL)!={order})return -1;'
            if (n+728)//729*729<R:code+=f'if(PAGE_ALIGN(n)!={(n+728)//729*729}UL)return -2;'
        code+='if(PAGE_ALIGN((int)-730)!=7625597484258UL || PAGE_ALIGN(0)!=0)return -3;return 42;}'
        self.execute(code)
    def test_context_fields_rescheduling_and_configuration(self):
        self.execute('''#include <asm/k3_preempt.h>
#include <asm/irqflags.h>
struct thread_info first,second;
int main(void){if(preempt_count()!=1)return -1;k3_preempt_bind(&first);arch_local_irq_enable();
preempt_disable();if(preempt_count()!=1 || preemptible())return -2;preempt_enable();if(!preemptible())return -3;
__preempt_count_add(SOFTIRQ_DISABLE_OFFSET);if(softirq_count()!=SOFTIRQ_DISABLE_OFFSET || !in_task() || in_serving_softirq())return -4;
__preempt_count_add(SOFTIRQ_OFFSET);if(interrupt_context_level()!=1 || !in_serving_softirq())return -5;
__preempt_count_add(HARDIRQ_OFFSET);if(interrupt_context_level()!=2 || hardirq_count()!=HARDIRQ_OFFSET)return -6;
__preempt_count_add(NMI_OFFSET);if(interrupt_context_level()!=3 || nmi_count()!=NMI_OFFSET)return -7;
__preempt_count_sub(NMI_OFFSET+HARDIRQ_OFFSET+SOFTIRQ_OFFSET+SOFTIRQ_DISABLE_OFFSET);if(preempt_count()!=0)return -8;
set_preempt_need_resched();if(!should_resched(0))return -9;preempt_count_set(1);if(!__preempt_count_dec_and_test())return -10;
k3_preempt_bind(&second);if(test_preempt_need_resched() || preempt_count()!=0)return -11;k3_preempt_bind(&first);if(!test_preempt_need_resched())return -12;
clear_preempt_need_resched();if(test_preempt_need_resched() || !preemptible())return -13;return 42;}
''')
        self.execute('#include <asm/k3_preempt.h>\nint main(void){preempt_count_set(0);preempt_disable();preempt_enable();if(preempt_count()!=0 || preemptible())return -1;return 42;}',count=False)
    def test_native_descriptors_and_transactional_range_maps(self):
        self.execute('''#include <asm/io.h>
#include <asm/pgtable.h>
#include <k3/control.h>
pte_t entry;
int main(void){if(!k3_pte_make(10460353202UL,PAGE_KERNEL,&entry))return -1;
unsigned long saved=entry.native;if(k3_pte_make(10460353203UL,PAGE_KERNEL,&entry) || entry.native!=saved)return -2;
if(!k3_pte_apply(0,43046721UL,&entry) || k3_pte_apply(0,43046721UL,&entry))return -3;
*(int *)43046721=42;if(*(int *)43046721!=42 || !k3_pte_remove(0,43046721UL))return -4;
entry.native=15;if(k3_pte_apply(0,43046721UL,&entry))return -5;
if(!k3t_map(0,43047450,14348907,3))return -6;
if(ioremap_page_range(43046721UL,43048179UL,4782969UL,PAGE_KERNEL)!=-12)return -7;
int pa=0;if(k3t_translate(0,43046721,1,&pa) || !k3t_translate(0,43047450,1,&pa) || pa!=14348907)return -8;
if(!k3t_unmap(0,43047450))return -9;
if(ioremap_page_range(43046721UL,43048179UL,4782969UL,PAGE_KERNEL))return -10;
if(!k3t_translate(0,43046721,3,&pa) || pa!=4782969)return -11;
if(!k3t_unmap(0,43046721) || !k3t_unmap(0,43047450))return -12;
if(ioremap_page_range(1,729,0,PAGE_KERNEL)!=-22 || ioremap_page_range(43046721UL,43047450UL,0,7)!=-22)return -13;
if(vmap_page_range(43046721UL,43047450UL,4782969UL,5))return -14;
if(!k3t_translate(0,43046721,4,&pa) || k3t_translate(0,43046721,2,&pa))return -15;
if(!k3t_unmap(0,43046721))return -16;return 42;}
''')
    def test_size_arithmetic_against_native_modular_oracle(self):
        values=[0,1,2,729,M,R-2,R-1];pairs=[(a,b) for a in values for b in values]
        code='#include <asm/k3_size.h>\nint main(void){unsigned long a,b,result;'
        for a,b in pairs:
            code+=f'a={a}UL;b={b}UL;'
            for op,fn in [('add',lambda a,b:a+b),('sub',lambda a,b:a-b),('mul',lambda a,b:a*b)]:
                exact=fn(a,b);overflow=int(exact<0 or exact>=R)
                code+=f'if(check_{op}_overflow(a,b,&result)!={overflow} || result!={exact%R}UL)return -1;'
                saturated=R-1 if overflow or (op=='sub' and (a==R-1 or b==R-1)) else exact
                code+=f'if(size_{op}(a,b)!={saturated}UL)return -2;'
        code+='unsigned int small;if(check_add_overflow((unsigned int)1,(unsigned int)2,&small) || small!=3)return -3;return 42;}'
        self.execute(code)
    def test_instruction_fetch_is_coherent_after_real_code_write(self):
        extra='.global fn_mutable\nfn_mutable: li r0,#1\nret\n'
        self.execute('''#include <asm/cacheflush.h>
int mutable(void);int main(void){if(mutable()!=1)return -1;
int *text=(int *)mutable;text[1]=42;flush_icache_range((unsigned long)text,(unsigned long)(text+2));return mutable();}
''',extra=extra)
    def test_actual_irq_enters_and_leaves_numeric_context(self):
        registers=''.join('push r'+str(i)+'\n' for i in range(7));restore=''.join('pop r'+str(i)+'\n' for i in reversed(range(7)))
        extra='.global fn_setup_vector\n.extern fn_irq_dispatch\nfn_setup_vector: li r0,irq_handler\nsetvec r0\nret\nirq_handler:\n'+registers+'call fn_irq_dispatch\n'+restore+'eret\n'
        self.execute('''#include <asm/k3_preempt.h>
#include <asm/irqflags.h>
int setup_vector(void);int events;int failed;
int irq_dispatch(void){*(int *)6007=2;__preempt_count_add(HARDIRQ_OFFSET);
if(interrupt_context_level()!=2 || !in_hardirq() || in_task())failed=1;events++;
__preempt_count_sub(HARDIRQ_OFFSET);return 0;}
int main(void){arch_local_irq_disable();preempt_count_set(0);setup_vector();*(int *)6007=4;arch_local_irq_enable();
int i=0;while(i<100){i++;}arch_local_irq_disable();if(events!=1 || failed || preempt_count()!=0 || !in_task())return -1;return 42;}
''',extra=extra)
    def test_external_octet_codec_overlap_and_validation(self):
        self.execute('''#include <asm/k3_swab.h>
unsigned char data[12];__u64 field;
int main(void){int i=0;while(i<8){data[i]=i+1;field.octets[i]=i+1;i++;}
if(!k3_swap_octets(data,data+2,8))return -1;i=0;while(i<8){if(data[i+2]!=8-i)return -2;i++;}
__swab64s(&field);i=0;while(i<8){if(field.octets[i]!=8-i)return -3;i++;}
data[0]=256;data[9]=77;if(k3_swap_octets(data,data+8,2) || data[9]!=77)return -4;
if(k3_swap_octets(data,data,3))return -5;return 42;}
''')
    def test_explicit_unsupported_interfaces_preserve_outputs(self):
        with tempfile.TemporaryDirectory(prefix='k3-mmio-invalid-') as directory:
            unit=Path(directory)/'bad.c';out=Path(directory)/'bad.o'
            cases=[('#include <asm/io.h>\nint main(void){return inw(0);}',[]),
                   ('#include <asm/vmalloc.h>\nint main(void){arch_vmap_pte_range_map_size(0);return 0;}',[]),
                   ('#include <asm/vmalloc.h>\nint main(void){arch_vmap_pte_supported_shift(0);return 0;}',[]),
                   ('#include <asm/io.h>\nint main(void){return readq(0);}',[]),
                   ('#include <asm/k3_preempt.h>\nint main(void){return 0;}',['-DCONFIG_SMP=1']),
                   ('#include <asm/k3_preempt.h>\nint main(void){return 0;}',['-DCONFIG_PREEMPTION=1']),
                   ('#include <asm/pgtable.h>\nint main(void){return 0;}',['-DCONFIG_MMU=1']),
                   ('#include <asm/mmu_context.h>\nint main(void){return init_new_context(0,0);}',[]),
                   ('#include <asm/k3_size.h>\nint main(void){int a=1,b=2,r;return check_add_overflow(a,b,&r);}',[]),
                   ('#include <asm/k3_size.h>\nint main(void){unsigned long a=1,b=2;const unsigned long r=0;return check_add_overflow(a,b,&r);}',[])]
            for text,flags in cases:
                unit.write_text(text);out.write_bytes(b'preserve')
                self.run_tool([ROOT/'tools/k3-linux-cc','-c','-I'+str(ROOT/'linux/arch/k3/include'),*flags,unit,'-o',out],False)
                self.assertEqual(out.read_bytes(),b'preserve')
    def test_numeric_context_fields_against_independent_oracle(self):
        rng=random.Random(82424);rows=[(0,0,0,0),(6560,6560,80,80)]+[(rng.randrange(6561),rng.randrange(6561),rng.randrange(81),rng.randrange(81)) for _ in range(30)]
        code='#include <asm/k3_preempt.h>\nint main(void){'
        for p,s,h,n in rows:
            count=p+s*3**8+h*3**16+n*3**20;level=3 if n else 2 if h else 1 if s%2 else 0
            code+=f'preempt_count_set({count});if(preempt_count()!={count} || softirq_count()!={s*3**8} || hardirq_count()!={h*3**16} || nmi_count()!={n*3**20} || irq_count()!={count-p} || interrupt_context_level()!={level} || in_task()!={int(level==0)})return -1;'
        code+='return 42;}';self.execute(code)
    def test_dynamic_alignment_and_argument_evaluation(self):
        values=[0,1,13,729,M+1,R-1];alignments=[1,3,9,729,R-1]
        code='#include <asm/k3_align.h>\nunsigned long calls;unsigned long next_value(void){calls++;return 7625597484257UL;}unsigned long next_alignment(void){calls++;return 729UL;}\nint main(void){unsigned long value,alignment;'
        for n in values:
            for a in alignments:
                code+=f'value={n}UL;alignment={a}UL;if(K3_ALIGN_DOWN(value,alignment)!={n//a*a}UL || K3_IS_ALIGNED(value,alignment)!={int(n%a==0)})return -1;'
                up=(n+a-1)//a*a
                if up<R:code+=f'if(K3_ALIGN_UP(value,alignment)!={up}UL)return -2;'
        code+='if(K3_ALIGN_UP(next_value(),next_alignment())!=7625597484258UL || calls!=2)return -3;return 42;}'
        self.execute(code)
    def test_invalid_operations_trap(self):
        cases=['#include <asm/io.h>\nint main(void){int value=256;readb(&value);return 42;}',
               '#include <asm/io.h>\nint main(void){int value;writew(65536,&value);return 42;}',
               '#include <asm/io.h>\nint main(void){iounmap((void *)1);return 42;}',
               '#include <asm/page.h>\nint main(void){PAGE_ALIGN(7625597484986UL);return 42;}',
               '#include <asm/page.h>\nint main(void){get_order(0);return 42;}',
               '#include <asm/k3_preempt.h>\nint main(void){preempt_count_set(6560);preempt_count_inc();return 42;}',
               '#include <asm/k3_preempt.h>\nint main(void){preempt_count_set(0);preempt_count_dec();return 42;}']
        for source in cases:self.execute(source,False)
if __name__=='__main__':unittest.main(verbosity=2)
