#!/usr/bin/env python3
"""Check native packed-tree three-way buddy against independent free-bin sets."""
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
PAGES=3**21
MAX=(3**27-1)//2
rng=random.Random(273243)

class Model:
    def __init__(self):
        self.active=False
        self.allocated={}
    def execute(self,op,a,b):
        result,output=0,12345
        if op==0:
            if 0<=b<=5 and 0<=a<=PAGES-3**b and a%(3**b)==0 and not self.allocated:
                self.active=True
                self.base,self.order,self.pages=a,b,3**b
                self.bins=[set() for _ in range(6)]
                self.bins[b].add(0)
                result=1
        elif op==1:
            if self.active and 0<=a<=self.order:
                candidates=[(offset,order) for order in range(a,self.order+1) for offset in self.bins[order]]
                if candidates:
                    offset,level=min(candidates)
                    self.bins[level].remove(offset)
                    while level>a:
                        level-=1
                        self.bins[level].update([offset+3**level,offset+2*3**level])
                    output=self.base+offset
                    assert output not in self.allocated
                    self.allocated[output]=a
                    result=1
        elif op==2:
            if self.active and a in self.allocated and self.allocated[a]==b:
                del self.allocated[a]
                offset,level,span=a-self.base,b,3**b
                self.bins[level].add(offset)
                while level<self.order:
                    group=offset//(3*span)*(3*span)
                    siblings={group,group+span,group+2*span}
                    if not siblings<=self.bins[level]: break
                    self.bins[level]-=siblings
                    level+=1
                    self.bins[level].add(group)
                    offset,span=group,span*3
                result=1
        else: result=-1
        if not self.active: return [result,output,-1,-1]
        free=self.pages-sum(3**order for order in self.allocated.values())
        assert free==sum(len(self.bins[o])*3**o for o in range(6))
        largest=max((o for o in range(6) if self.bins[o]),default=-1)
        return [result,output,free,largest]

model=Model()
commands=[]
expected=[]

def step(op,a=0,b=0):
    commands.append((op,a,b))
    expected.extend(model.execute(op,a,b))
    if (len(commands)-1)%16==0:
        expected.append(int(model.active))

for command in [(1,0,0),(2,0,0),(0,0,-1),(0,1,5),(0,0,2),
                (1,1,0),(1,1,0),(1,1,0),(1,1,0),(0,6561,3),
                (2,3,0),(2,3,1),(2,3,1),(2,0,1),(2,6,1),
                (1,2,0),(2,0,1),(2,0,2),(0,PAGES-243,5),
                (0,MAX,5),(0,0,MAX),(2,-MAX,0),(2,MAX,0)]:
    step(*command)
for _ in range(600):
    choice=rng.random()
    if choice<0.55:
        step(1,rng.randrange(-1,7))
    elif choice<0.88:
        if model.allocated and rng.random()<0.75:
            pfn=rng.choice(list(model.allocated))
            order=model.allocated[pfn]
            if rng.random()<0.3: order=rng.randrange(-1,7)
            step(2,pfn,order)
        else:
            step(2,rng.choice([-1,0,6561,PAGES-1,MAX]),rng.randrange(-1,7))
    elif choice<0.97:
        step(0,rng.choice([0,1,6561,PAGES-243,PAGES-1]),rng.randrange(-1,7))
    else: step(99)
for pfn,order in list(model.allocated.items()): step(2,pfn,order)
step(0,PAGES-243,5)
for _ in range(244): step(1,0)
owned=list(model.allocated.items())
rng.shuffle(owned)
for pfn,order in owned: step(2,pfn,order)
step(1,5)
step(2,PAGES-243,5)
# Force a structural audit of the final fully coalesced tree.
last=(len(commands)-1)
if last%16!=0: expected.append(1)
audits=(len(commands)+15)//16+int(last%16!=0)
assert model.bins[5]=={0} and not model.allocated

with tempfile.TemporaryDirectory(prefix='k3-native-buddy-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    source.write_text('#include "'+str(ROOT/'linux/native/lib/bitmap.c')+'"\n'+
                      '#include "'+str(ROOT/'linux/native/lib/buddy.c')+'"\n'+'''
int host_number();
int main() {
    int tests=host_number(); int row;
    for (row=0; row<tests; row++) {
        int opcode=host_number(); int a=host_number(); int b=host_number();
        int output=12345; int result=-1;
        if (opcode==0) result=k3t_buddy_init(a,b);
        else if (opcode==1) result=k3t_buddy_alloc(a,&output);
        else if (opcode==2) result=k3t_buddy_free(a,b);
        print(result); print(output);
        print(k3t_buddy_free_pages()); print(k3t_buddy_largest_order());
        if (row%16==0 || row==tests-1) print(k3t_buddy_validate());
    }
    return 0;
}
''')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--stack','2000000','-o',str(assembly)],check=True,timeout=30)
    with assembly.open('a') as stream: stream.write('\nfn_host_number:\n    trap #5\n    ret\n')
    subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,timeout=20)
    data=str(len(commands))+'\n'+''.join(f'{op} {a} {b}\n' for op,a,b in commands)
    result=subprocess.run([VM,'--stack','2000000','-d','-s','100000000',str(image)],
                          input=data,capture_output=True,text=True,check=False,timeout=60)
    assert result.returncode==0,(result.returncode,result.stdout[-1500:],result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    if actual!=expected:
        for i,(got,want) in enumerate(zip(actual,expected)):
            assert got==want,(i,got,want)
        raise AssertionError(('output length',len(actual),len(expected)))
    assert 'r7 = 2000000\n' in result.stdout,result.stdout[-300:]
    executed=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_buddy: {len(commands)} transitions, {len(commands)*4} result comparisons, {audits} structural audits, {executed} guest instructions, 0 failures')
