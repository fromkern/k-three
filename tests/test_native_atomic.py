#!/usr/bin/env python3
"""Check balanced-word local operations and real interrupt lost-update stress."""
from pathlib import Path
import os
import random
import re
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
R=3**27
MAX=(R-1)//2
rng=random.Random(27251)
edges=[-MAX,-MAX+1,-1,0,1,MAX-1,MAX]
cases=[(a,b) for a in edges for b in edges]
cases += [(rng.randint(-MAX,MAX),rng.randint(-MAX,MAX)) for _ in range(128)]
inputs=[]; expected=[]
for i,(old,delta) in enumerate(cases):
    desired=rng.randint(-MAX,MAX)
    comparison=old if i%2 else (old+1+MAX)%R-MAX
    irq=i%2
    target=1594323 if i%2 else MAX
    output=target+1
    if output>MAX: output-=R
    inputs.append(f'{old} {delta} {comparison} {desired} {irq} {target} {output}')
    added=(old+delta+MAX)%R-MAX
    expected += [1,old,desired,irq,1,old,desired if comparison==old else old,irq,1,added,added,irq]
expected += [0,777,1,0,555,1,0,0,0,777,555,1]
with tempfile.TemporaryDirectory(prefix='k3-native-atomic-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    source.write_text(''.join('#include "'+str(ROOT/'linux/native/lib'/name)+'"\n'
                             for name in ('page.c','control.c','atomic.c'))+'''
int host_number(); int setup_vector();
int counter=0; int events=0; int atomic_events=0; int naive_events=0; int lost=0;
int irq_dispatch(){
 int *timer=6007; *timer=2;
 if(k3t_read(10)!=6 || k3t_read(29)!=0 || k3t_read(13)!=0 || k3t_read(12)!=0) return -1;
 events+=1; counter+=1000;
 *timer=1; return 0;
}
int main(){
 int cut=0; k3t_pfn_to_addr(k3t_addr_to_pfn(3812798742493),&cut);
 if(k3t_map(0,1594323,1594323,3)==0 || k3t_map(0,cut,cut,3)==0) return -2;
 int tests=host_number(); int row;
 for(row=0;row<tests;row++){
  int old=host_number(); int delta=host_number(); int comparison=host_number();
  int desired=host_number(); int irq=host_number();
  int *target=host_number(); int *out=host_number();
  k3t_write(17,irq);
  *target=old; *out=12345;
  print(k3t_atomic_exchange(target,desired,out)); print(*out); print(*target); print(k3t_read(17));
  *target=old; *out=12345;
  print(k3t_atomic_cmpxchg(target,comparison,desired,out)); print(*out); print(*target); print(k3t_read(17));
  *target=old; *out=12345;
  print(k3t_atomic_add(delta,target,out)); print(*out); print(*target); print(k3t_read(17));
 }
 if(k3t_map(0,1595052,1594323,3)==0) return -6;
 int *target=1594323; int *alias=1595052; int *out=1594324;
 *target=777; *out=555; k3t_write(17,1);
 print(k3t_atomic_exchange(target,42,alias)); print(*target); print(k3t_read(17));
 print(k3t_atomic_exchange(6000,42,out)); print(*out); print(k3t_read(17));
 print(k3t_atomic_add(1,0,out)); print(k3t_local_irq_restore(2));
 k3t_write(1,0); k3t_write(2,1594323); k3t_write(4,1); k3t_command(3);
 print(k3t_atomic_exchange(target,42,out)); print(*target); print(*out); print(k3t_read(17));
 k3t_write(4,3); k3t_command(3);
 k3t_local_irq_save(); setup_vector();
 int *interval=6006; int *timer=6007;
 *interval=251; *timer=1; k3t_local_irq_restore(1);
 int i; int result=0;
 for(i=0;i<200;i++) if(k3t_atomic_add(1,&counter,&result)==0) return -3;
 k3t_local_irq_save(); *timer=2;
 atomic_events=events;
 if(events<=0 || counter!=200+events*1000) return -4;
 counter=0; events=0;
 *timer=1; k3t_local_irq_restore(1);
 for(i=0;i<100;i++){
  int observed=counter; int j;
  for(j=0;j<20;j++){int delay=j+1;}
  counter=observed+1;
 }
 k3t_local_irq_save(); *timer=2;
 naive_events=events; lost=100+events*1000-counter;
 if(events<=0 || lost<=0) return -5;
 return 42;
}
''')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--library','-o',str(assembly)],check=True,timeout=30)
    entry=scratch/'entry.s'
    entry.write_text('''li r7,#2000000
call fn_main
li r1,g_atomic_events
load r1,[r1]
li r2,g_lost
load r2,[r2]
li r4,g_naive_events
load r4,[r4]
halt
fn_host_number:
trap #5
ret
fn_setup_vector:
li r0,irq_handler
setvec r0
ldi r0,#0
ret
irq_handler:
push r0
push r1
push r2
push r3
push r4
push r5
push r6
call fn_irq_dispatch
brnz r0,irq_failed
pop r6
pop r5
pop r4
pop r3
pop r2
pop r1
pop r0
eret
irq_failed:
halt
.include "'''+str(assembly)+'"\n')
    subprocess.run([ASM,'--base','1000000',str(entry),'-o',str(image)],check=True,timeout=20)
    result=subprocess.run([VM,'--control','--stack','2000000','-d','-s','10000000',str(image)],
                          input=str(len(cases))+'\n'+'\n'.join(inputs)+'\n',
                          capture_output=True,text=True,check=False,timeout=60)
    assert result.returncode==0,(result.returncode,result.stdout[-1500:],result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    assert actual==expected,('atomic model',actual[-24:],expected[-24:],result.stdout[-500:])
    regs={int(r):int(v) for r,v in re.findall(r'^r([0-7]) = (-?\d+)$',result.stdout,re.M)}
    assert regs[0]==42 and regs[1]>0 and regs[2]>0 and regs[4]>0,regs
    assert regs[7]==2000000,regs
print(f'test_native_atomic: {len(cases)} word vectors, {len(expected)} comparisons; protected IRQs={regs[1]}, unprotected lost increments={regs[2]}, 0 failures')
