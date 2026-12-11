#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native Linux logical bitops: independent 0/1-trit oracle and real IRQ state."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
INCLUDES=['-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include')]
class KernelBitops(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory(prefix='k3-kernel-bitops-');self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def run_tool(self,args,good=True,**kwargs):
        r=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=120,**kwargs)
        self.assertEqual(r.returncode==0,good,(args,r.stdout,r.stderr));return r
    def image(self,source,extra=""):
        user=self.path/'probe.c';user.write_text(source)
        units=[user,ROOT/'linux/arch/k3/lib/bitops.c',ROOT/'linux/arch/k3/lib/math.c',ROOT/'linux/native/lib/control.c',ROOT/'linux/native/lib/atomic.c']
        objects=[]
        for i,unit in enumerate(units):
            obj=self.path/f'unit{i}.o'
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',*INCLUDES,unit,'-o',obj]);objects.append(obj)
        entry=self.path/'entry.s';obj=self.path/'entry.o'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n'+extra)
        self.run_tool([ASM,'-r',entry,'-o',obj]);return [obj,*objects]
    def execute(self,source,good=True,extra=""):
        objs=self.image(source,extra)
        for base in [1000000,(3**27-1)//2+1000]:
            image=self.path/'image.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,*objs,'-o',image])
            result=self.run_tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
            if good:self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
            else:self.assertEqual(result.returncode,2);self.assertIn('reason=explicit',result.stdout)
    def test_updates_against_boolean_trit_oracle_and_irq_restore(self):
        rng=random.Random(27001);cases=[]
        for op in range(6):
            for nr in [0,1,26,27,53,54,79,80]:cases.append((op,nr))
        cases += [(rng.randrange(6),rng.randrange(81)) for _ in range(32)]
        arrays={name:[] for name in ['operation','index','initial','expected','old']}
        for op,nr in cases:
            bits=[rng.randrange(2) for _ in range(81)];old=bits[nr]
            initial=[sum(bits[w*27+t]*3**t for t in range(27)) for w in range(3)]
            bits[nr]=1 if op%3==0 else 0 if op%3==1 else 1-old
            expected=[sum(bits[w*27+t]*3**t for t in range(27)) for w in range(3)]
            for name,value in [('operation',[op]),('index',[nr]),('initial',initial),('expected',expected),('old',[old])]:arrays[name]+=value
        code='#include <asm/bitops.h>\n#include <k3/atomic.h>\n'
        for name,values in arrays.items():code+='unsigned long '+name+'['+str(len(values))+']={'+','.join(map(str,values))+'};\n'
        code+='''unsigned long flags[3];int main(void){int i=0;'''+f'while(i<{len(cases)})' +'''{
 int irq=i%2;k3t_write(17,irq);int w=0;while(w<3){flags[w]=initial[i*3+w];w++;}
 unsigned long n=index[i];int op=operation[i];int seen=0;
 if(op==0)seen=test_and_set_bit(n,flags);else if(op==1)seen=test_and_clear_bit(n,flags);
 else if(op==2)seen=test_and_change_bit(n,flags);else if(op==3)seen=__test_and_set_bit(n,flags);
 else if(op==4)seen=__test_and_clear_bit(n,flags);else seen=__test_and_change_bit(n,flags);
 if(seen!=old[i] || k3t_read(17)!=irq)return -1;
 w=0;while(w<3){if(flags[w]!=expected[i*3+w])return -2;w++;}i++;}
 k3t_write(17,0);set_bit(0,flags);clear_bit(0,flags);change_bit(0,flags);
 if(!test_bit_acquire(0,flags))return -3;clear_bit_unlock(0,flags);
 if(test_and_set_bit_lock(0,flags))return -4;__clear_bit_unlock(0,flags);
 __set_bit(0,flags);__change_bit(0,flags);__clear_bit(0,flags);
 if(test_bit(0,flags) || k3t_read(17)!=0)return -5;return 42;}
'''
        self.execute(code)
    def test_scans_and_native_word_boundaries(self):
        self.execute('''#include <asm/bitops.h>
unsigned long map[3]={0,0,0};int main(void){
if(ffs(0)!=0 || fls(0)!=0 || hweight_long(0)!=0 || find_first_bit(map,81)!=81 || find_next_bit(map,81,100)!=81)return -1;
__set_bit(26,map);__set_bit(27,map);__set_bit(80,map);
if(find_first_bit(map,81)!=26 || find_next_bit(map,81,27)!=27 || find_next_bit(map,81,28)!=80)return -2;
if(find_first_zero_bit(map,81)!=0 || find_next_zero_bit(map,81,26)!=28 || find_first_bit(map,26)!=26)return -3;
if(ffs(2541865828329)!=27 || fls(2541865828329UL)!=27 || __ffs(3UL)!=1 || __fls(3UL)!=1 || ffz(1UL)!=1)return -4;
if(hweight_long(3812798742493UL)!=27 || fls_long(3812798742493UL)!=27)return -5;return 42;}
''')
    def test_invalid_ternary_digit_traps_instead_of_binary_coercion(self):
        self.execute('#include <asm/bitops.h>\nunsigned long value=2;int main(void){return test_bit(0,&value);}',False)
    def test_irq_interleaving_preserves_flags_and_exposes_unprotected_loss(self):
        registers=''.join('push r'+str(i)+'\n' for i in range(7))
        restore=''.join('pop r'+str(i)+'\n' for i in reversed(range(7)))
        extra='.global fn_setup_vector\n.extern fn_irq_dispatch\nfn_setup_vector: li r0,irq_handler\nsetvec r0\nldi r0,#0\nret\nirq_handler:\n'+registers+'call fn_irq_dispatch\n'+restore+'eret\n'
        self.execute('''#include <asm/bitops.h>
#include <k3/atomic.h>
int setup_vector(void);unsigned long shared=0;int events=0;
int irq_dispatch(void){int *timer=(int *)6007;*timer=2;__change_bit(1,&shared);events++;*timer=1;return 0;}
int main(void){k3t_write(17,0);setup_vector();*(int *)6006=409;*(int *)6007=1;k3t_write(17,1);
int i=0;int protected_events=0;int lost=0;
while(i<16){test_and_change_bit(0,&shared);int saved=k3t_local_irq_save();
if(test_bit(1,&shared)!=events%2)return -1;protected_events=events;k3t_local_irq_restore(saved);i++;}
i=0;while(i<16){__test_and_change_bit(0,&shared);int saved=k3t_local_irq_save();
if(test_bit(1,&shared)!=events%2)lost++;k3t_local_irq_restore(saved);i++;}
k3t_write(17,0);*(int *)6007=2;if(protected_events==0 || events<=protected_events || lost==0)return -2;return 42;}
''',extra=extra)
    def test_math_is_numeric_base_two_not_native_flag_positions(self):
        values=[0,1,2,3,8,9,27,3**26,(3**27-1)//2,3**27-1]
        code='#include <asm/k3_math.h>\n#include <asm/bitops.h>\n'
        code+='int constant_floor=const_ilog2(7625597484986UL);int extent[ilog2(27UL)+1];\n'
        code+='int main(void){if(constant_floor!=42 || sizeof(extent)!=5)return -1;unsigned long n=0;'
        for value in values:
            floor=max(0,value.bit_length()-1);ceil=0 if value<=1 else (value-1).bit_length()
            code+=f'n={value}UL;if(ilog2(n)!={floor} || order_base_2(n)!={ceil} || is_power_of_2(n)!={int(value!=0 and value&(value-1)==0)})return -2;'
        code+='if(fls_long(2541865828329UL)!=27 || ilog2(2541865828329UL)!=41)return -3;'
        code+='if(roundup_pow_of_two(27)!=32UL || rounddown_pow_of_two(27)!=16UL)return -4;int count=0;'
        code+='if(__builtin_constant_p(count++) || count!=0 || __builtin_constant_p(1/0) || !__builtin_constant_p(3*3))return -5;return 42;}'
        self.execute(code)
        self.execute('#include <asm/k3_math.h>\nint main(void){return roundup_pow_of_two(7625597484986UL);}',False)
    def test_real_register_frame_and_zero_storage_gnu_types(self):
        extra='.global fn_makeframe\n.extern fn_inspect\nfn_makeframe:\npush r6\npush r3\n'
        extra+=''.join('li r'+str(i)+',#'+str(10+i)+'\n' for i in range(7))
        extra+=''.join('push r'+str(i)+'\n' for i in range(7))
        extra+='mov r0,r7\ncall fn_inspect\naddi r7,#7\npop r3\npop r6\nret\n'
        self.execute('''#include <asm/ptrace.h>
#include <asm/thread_info.h>
#include <asm/processor.h>
struct Empty{};struct Empty empty={};struct Outer{struct Empty zero;int value;};
struct Empty *zero=(struct Empty *)0+3812798742493;
int inspect(const struct pt_regs *frame){
if(frame->r0!=10 || frame->r1!=11 || frame->r2!=12 || frame->r3!=13 || frame->r4!=14 || frame->r5!=15 || frame->r6!=16)return -1;return 42;}
int makeframe(void);int main(void){if(sizeof(struct pt_regs)!=7 || sizeof(struct thread_info)!=4 || sizeof(struct thread_struct)!=5)return -2;
if(sizeof(empty)!=0)return -31;if(sizeof(struct Outer)!=1)return -32;if(__builtin_offsetof(struct Outer,value)!=0)return -33;if(zero!=0)return -34;return makeframe();}
''',extra=extra)
    def test_host_headers_and_smp_are_not_accepted(self):
        r=self.run_tool([ROOT/'tools/k3-linux-cc','-E',*INCLUDES,'-xc','-'],input='#include <asm/bitops.h>\n')
        self.assertNotIn('stdint.h',r.stdout);self.assertNotIn('stdbool.h',r.stdout)
        self.run_tool([ROOT/'tools/k3-linux-cc','-E','-DCONFIG_SMP=1',*INCLUDES,'-xc','-'],False,input='#include <asm/bitops.h>\n')
if __name__=='__main__':unittest.main(verbosity=2)
