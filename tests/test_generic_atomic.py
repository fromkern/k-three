#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Verify native generic exchange operations and their UP/IRQ contract."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativeGenericAtomic(unittest.TestCase):
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,body,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-generic-atomic-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text('#include <asm/cmpxchg.h>\n'+body)
            objects=[]
            units=[source,ROOT/'linux/arch/k3/lib/irqflags.c',ROOT/'linux/native/lib/control.c',ROOT/'linux/native/lib/atomic.c']
            for i,unit in enumerate(units):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'start.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n');start=work/'start.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
    def test_pointer_domain_expected_values_and_irq_restoration(self):
        self.execute("""int main(void){
int *slot=(int *)7625597484986UL,*expected=(int *)3812798742494UL;
arch_local_irq_disable();
if(try_cmpxchg(&slot,&expected,(int *)1) || expected!=(int *)7625597484986UL || slot!=expected || !arch_irqs_disabled())return -1;
arch_local_irq_enable();
if(!try_cmpxchg(&slot,&expected,(int *)3812798742494UL) || expected!=(int *)7625597484986UL || slot!=(int *)3812798742494UL || arch_irqs_disabled())return -2;
if(xchg(&slot,(int *)1)!=(int *)3812798742494UL || slot!=(int *)1)return -3;
if(cmpxchg(&slot,(int *)2,(int *)3)!=(int *)1 || slot!=(int *)1)return -4;
if(cmpxchg(&slot,(int *)1,(int *)3)!=(int *)1 || slot!=(int *)3)return -5;
return 42;}""")
    def test_scalar_boundaries_and_single_operand_evaluation(self):
        self.execute("""int object=3812798742493,expected;int pcalls,ecalls,vcalls;
int *ptr(void){pcalls++;return &object;}
int *eptr(void){ecalls++;return &expected;}
int value(void){vcalls++;return -3812798742493;}
int main(void){expected=1;
if(try_cmpxchg(ptr(),eptr(),value()) || pcalls!=1 || ecalls!=1 || vcalls!=1 || expected!=3812798742493)return -1;
if(!try_cmpxchg(ptr(),eptr(),value()) || pcalls!=2 || ecalls!=2 || vcalls!=2 || object!=-3812798742493 || expected!=3812798742493)return -2;
if(xchg(ptr(),value())!=-3812798742493 || pcalls!=3 || vcalls!=3)return -3;
if(cmpxchg(ptr(),value(),42)!=-3812798742493 || object!=42 || pcalls!=4 || vcalls!=4)return -4;
unsigned long natural=7625597484986UL,expect=natural;
if(!try_cmpxchg(&natural,&expect,3812798742494UL) || natural!=3812798742494UL || expect!=7625597484986UL)return -5;
unsigned char narrow=19682,old=19682;
if(!try_cmpxchg(&narrow,&old,42) || narrow!=42 || old!=19682 || xchg(&narrow,19682)!=42 || narrow!=19682)return -6;
return 42;}""")
    def test_invalid_objects_types_and_smp_diagnose(self):
        cases=[('int main(void){int a[2];return xchg(&a,1);}',[]),
               ('int main(void){const int a=1;return xchg(&a,2);}',[]),
               ('int main(void){unsigned long a=1;int expected=1;return try_cmpxchg(&a,&expected,2);}',[]),
               ('int main(void){return 42;}',['-DCONFIG_SMP=1'])]
        with tempfile.TemporaryDirectory(prefix='k3-atomic-invalid-') as directory:
            work=Path(directory)
            for i,(body,flags) in enumerate(cases):
                unit=work/f'{i}.c';unit.write_text('#include <asm/cmpxchg.h>\n'+body);out=work/f'{i}.s';out.write_text('preserve')
                self.tool([ROOT/'tools/k3-linux-cc','-S','-I'+str(ROOT/'linux/arch/k3/include'),*flags,unit,'-o',out],False)
                self.assertEqual(out.read_text(),'preserve')
if __name__=='__main__':unittest.main(verbosity=2)
