#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Verify native two-word Linux task flags without a scalar aggregate ABI."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativeTaskFlags(unittest.TestCase):
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,body,good=True,extra=""):
        with tempfile.TemporaryDirectory(prefix='k3-task-flags-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text('#include <asm/k3_task_flags.h>\n#include <asm/k3_rcu.h>\n'+body)
            objects=[]
            units=[source,ROOT/'linux/arch/k3/lib/task_flags.c',ROOT/'linux/arch/k3/lib/rcu_identity.c',ROOT/'linux/arch/k3/lib/irqflags.c',ROOT/'linux/arch/k3/lib/bitops.c',ROOT/'linux/native/lib/control.c',ROOT/'linux/native/lib/atomic.c']
            for i,unit in enumerate(units):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'start.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n'+extra);start=work/'start.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
    def test_native_maple_height_and_boolean_flags_are_independent(self):
        body='#include <asm/k3_maple.h>\nint main(void){unsigned int height=0;unsigned long flags=0;int h;'
        names=['K3_MT_ALLOC_RANGE','K3_MT_USE_RCU','K3_MT_LOCK_IRQ','K3_MT_LOCK_BH','K3_MT_ALLOC_WRAPPED']
        values=[1,3,6561,19683,177147]
        for i in range(32):
            parts=[n for b,n in enumerate(names) if i//2**b%2]
            value=sum(v for b,v in enumerate(values) if i//2**b%2)
            body+='flags='+('|'.join(parts) or '0')+';'
            body+=f'if(flags!={value}UL)return -1;'
            body+='h=0;while(h<32){k3_maple_height_write(&height,h);'
            body+=f'if(k3_maple_height_read(&height)!=h || flags!={value}UL)return -2;h++;}}'
            body+=f'if(k3_flags_word_clear(flags,K3_MT_USE_RCU)!={value-(3 if i%4>=2 else 0)}UL || height!=31)return -3;'
        body+='if(K3_MT_LOCK_EXTERN!=(K3_MT_LOCK_IRQ|K3_MT_LOCK_BH))return -4;return 42;}'
        self.execute(body)
        for value in ['32','7625597484986UL']:
            self.execute('#include <asm/k3_maple.h>\nint main(void){unsigned int h;k3_maple_height_write(&h,'+value+');return 42;}',False)

    def test_all_positions_and_cross_word_snapshots(self):
        code='const struct k3_task_flags initial[32]={'+','.join(f'K3_TASK_FLAG_INIT({i})' for i in range(32))+'};struct k3_task_flags flags,saved,mask,added;int main(void){k3_task_flags_zero(&flags);'
        for i in range(32):
            a=3**i if i<27 else 0;b=3**(i-27) if i>=27 else 0
            code+=f'if(initial[{i}].words[0]!={a}UL || initial[{i}].words[1]!={b}UL)return -9;'
            code+=f'if(k3_pf_masks[{i}].words[0]!={a}UL || k3_pf_masks[{i}].words[1]!={b}UL)return -1;'
            code+=f'k3_task_flags_set(&flags,&k3_pf_masks[{i}]);if(!k3_task_flags_test(&flags,&k3_pf_masks[{i}]))return -2;'
        code+=f'if(sizeof(flags)!=2 || flags.words[0]!={M}UL || flags.words[1]!=121)return -3;'
        code+='k3_task_flags_copy(&saved,&flags);k3_task_flags_zero(&mask);k3_task_flags_set(&mask,&PF_NO_SETAFFINITY);k3_task_flags_set(&mask,&PF_SUSPEND_TASK);'
        code+='k3_task_flags_clear(&flags,&mask);if(k3_task_flags_test(&flags,&mask) || !k3_task_flags_test(&flags,&PF_MCE_EARLY))return -4;'
        code+='k3_task_flags_restore(&flags,&saved,&mask);if(!k3_task_flags_test(&flags,&PF_SUSPEND_TASK) || !k3_task_flags_test(&flags,&PF_NO_SETAFFINITY))return -5;'
        code+='k3_task_flags_clear(&flags,&PF_SUSPEND_TASK);k3_task_flags_save_set(&flags,&mask,&added);if(added.words[0]!=0 || added.words[1]!=81 || flags.words[0]!=saved.words[0] || flags.words[1]!=121)return -6;'
        code+='k3_task_flags_clear(&flags,&added);if(k3_task_flags_test(&flags,&PF_SUSPEND_TASK) || !k3_task_flags_test(&flags,&PF_NO_SETAFFINITY))return -7;'
        code+='k3_task_flags_assign(&flags,&PF_SUSPEND_TASK,1);k3_task_flags_copy(&flags,&flags);k3_task_flags_restore(&flags,&flags,&flags);k3_task_flags_clear(&flags,&flags);if(flags.words[0] || flags.words[1])return -8;'
        code+='return 42;}';self.execute(code)
    def test_fork_clear_mask_preserves_inherited_high_flags(self):
        self.execute('struct k3_task_flags flags=K3_TASK_FLAG_INIT(31);\nint main(void){k3_task_flags_set(&flags,&PF_SUPERPRIV);k3_task_flags_set(&flags,&PF_WQ_WORKER);\nk3_task_flags_set(&flags,&PF_IDLE);k3_task_flags_set(&flags,&PF_NO_SETAFFINITY);\nk3_task_flags_set(&flags,&PF_KTHREAD);k3_task_flags_set(&flags,&PF_MCE_EARLY);\nk3_task_flags_clear(&flags,&k3_pf_fork_clear_mask);k3_task_flags_set(&flags,&PF_FORKNOEXEC);\nif(k3_task_flags_test(&flags,&k3_pf_fork_clear_mask) ||\n!k3_task_flags_test(&flags,&PF_KTHREAD) || !k3_task_flags_test(&flags,&PF_MCE_EARLY) ||\n!k3_task_flags_test(&flags,&PF_SUSPEND_TASK) || !k3_task_flags_test(&flags,&PF_FORKNOEXEC))return -1;\nreturn 42;}')

    def test_restore_against_independent_boolean_oracle(self):
        rng=random.Random(320027);code='struct k3_task_flags state,old,mask;int main(void){'
        def cells(bits):return [sum(v*3**i for i,v in enumerate(bits[:27])),sum(v*3**i for i,v in enumerate(bits[27:]))]
        for _ in range(16):
            a,b,c=[[rng.randrange(2) for _ in range(32)] for _ in range(3)]
            for name,bits in [('state',a),('old',b),('mask',c)]:
                x,y=cells(bits);code+=f'{name}.words[0]={x}UL;{name}.words[1]={y}UL;'
            x,y=cells([v if pick else original for original,v,pick in zip(a,b,c)])
            code+=f'k3_task_flags_restore(&state,&old,&mask);if(state.words[0]!={x}UL || state.words[1]!={y}UL)return -1;'
        code+='return 42;}';self.execute(code)
    def test_nested_single_flag_scopes_and_job_control(self):
        self.execute("""struct k3_task_flags f;struct k3_jobctl job;
int main(void){k3_task_flags_zero(&f);
unsigned int outer=k3_task_flag_scope_save(&f,&PF_MEMALLOC_PIN);
unsigned int inner=k3_task_flag_scope_save(&f,&PF_MEMALLOC_PIN);
if(outer!=1 || inner!=0 || !k3_task_flags_test(&f,&PF_MEMALLOC_PIN))return -1;
k3_task_flags_set(&f,&PF_IDLE);k3_task_flag_scope_restore(&f,&PF_MEMALLOC_PIN,inner);
if(!k3_task_flags_test(&f,&PF_MEMALLOC_PIN))return -2;
k3_task_flag_scope_restore(&f,&PF_MEMALLOC_PIN,outer);
if(k3_task_flags_test(&f,&PF_MEMALLOC_PIN) || !k3_task_flags_test(&f,&PF_IDLE))return -3;
job.stop_signal=65535;k3_task_flags_set(&job.flags,&k3_pf_masks[27]);
if(sizeof(job)!=3 || job.flags.words[0] || job.flags.words[1]!=1 || job.stop_signal!=65535)return -4;
if(k3_jobctl_trap_mask.words[0]!=4649045868UL || k3_jobctl_pending_mask.words[0]!=4778186031UL)return -5;
if(k3_flags_word_clear(3812798742493UL,2541865828330UL)!=1270932914163UL)return -6;
return 42;}""")
        self.execute('struct k3_task_flags f,mask;int main(void){k3_task_flag_scope_save(&f,&mask);return 42;}',False)
    def test_rcu_identity_and_accidental_invocation(self):
        self.execute('int main(void){void (*f)(struct callback_head *)=k3_rcu_head_unqueued;if(f!=k3_rcu_head_unqueued || f==0)return -1;return 42;}')
        self.execute('int main(void){k3_rcu_head_unqueued(0);return 42;}',False)
    def test_irq_observers_never_see_torn_multiword_updates(self):
        registers=''.join('push r'+str(i)+'\n' for i in range(7))
        restore=''.join('pop r'+str(i)+'\n' for i in reversed(range(7)))
        extra='.global fn_setup_vector\n.extern fn_irq_dispatch\nfn_setup_vector: li r0,irq_handler\nsetvec r0\nldi r0,#0\nret\nirq_handler:\n'+registers+'call fn_irq_dispatch\n'+restore+'eret\n'
        self.execute("""#include <asm/irqflags.h>
#include <asm/thread_info.h>
#include <asm/bitops.h>
int setup_vector(void);struct k3_task_flags shared,mask;volatile int events,torn;
int irq_dispatch(void){*(int *)6007=2;
if((shared.words[0]!=0)!=(shared.words[1]!=0))torn++;
events++;*(int *)6007=1;return 0;}
int main(void){arch_local_irq_disable();setup_vector();
k3_task_flags_set(&mask,&PF_NO_SETAFFINITY);k3_task_flags_set(&mask,&PF_SUSPEND_TASK);
*(int *)6006=97;*(int *)6007=1;arch_local_irq_enable();
int i=0;while(i<16){k3_task_flags_set(&shared,&mask);k3_task_flags_clear(&shared,&mask);i++;}
arch_local_irq_disable();if(torn || !events)return -1;
shared.words[0]=2541865828329UL;int before=events;arch_local_irq_enable();
while(events==before){}arch_local_irq_disable();*(int *)6007=2;if(!torn)return -2;
k3_task_flags_zero(&shared);if(!arch_irqs_disabled())return -3;
struct thread_info ti;ti.flags=0;set_bit(TIF_NEED_RESCHED,&ti.flags);
if(sizeof(ti)!=4 || ti.flags!=3 || !test_bit(TIF_NEED_RESCHED,&ti.flags) || !arch_irqs_disabled())return -4;
arch_local_irq_enable();k3_task_flags_set(&shared,&mask);if(arch_irqs_disabled())return -5;
return 42;}""",extra=extra)
    def test_invalid_trits_tails_and_snapshot_alias_trap(self):
        for word,value in [(0,2),(0,M+1),(1,2),(1,122),(1,243)]:
            self.execute(f'struct k3_task_flags f;int main(void){{f.words[{word}]={value}UL;k3_task_flags_set(&f,&PF_IDLE);return 42;}}',False)
        self.execute('struct k3_task_flags f;int main(void){k3_task_flags_save_set(&f,&PF_IDLE,&f);return 42;}',False)
    def test_legacy_scalar_access_and_masks_do_not_compile(self):
        cases=['int main(void){return PF_IDLE;}', 'struct k3_task_flags f;int main(void){return f & PF_IDLE;}',
               'struct k3_task_flags f;int main(void){unsigned long x=f;return x;}',
               'int main(void){return PF_IDLE | PF_KTHREAD;}',
               'struct k3_task_flags f;int main(void){f=0;return 42;}',
               'struct k3_task_flags f=K3_TASK_FLAG_INIT(-1);',
               'struct k3_task_flags f=K3_TASK_FLAG_INIT(32);']
        with tempfile.TemporaryDirectory(prefix='k3-task-invalid-') as directory:
            work=Path(directory)
            for i,body in enumerate(cases):
                unit=work/f'{i}.c';unit.write_text('#include <asm/k3_task_flags.h>\n'+body);out=work/f'{i}.s';out.write_text('preserve')
                self.tool([ROOT/'tools/k3-linux-cc','-S','-I'+str(ROOT/'linux/arch/k3/include'),unit,'-o',out],False)
                self.assertEqual(out.read_text(),'preserve')
if __name__=='__main__':unittest.main(verbosity=2)
