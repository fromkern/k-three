#!/usr/bin/env python3
"""Model native word moves/fills/compares across the signed address cut."""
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
def encode(value): return value if value<=MAX else value-R
rng=random.Random(270613)
bases=[0,2**32-16,MAX-15,R-32]
cases=[]
for base in bases:
    for operation,dst,src,count in [(0,16,8,16),(0,8,16,16),(0,0,0,32),
                                    (0,0,0,0),(1,0,0,32),(0,0,0,-1),
                                    (1,0,0,-MAX)]:
        cases.append((base,operation,dst,src,count,rng.choice([-MAX,0,MAX])))
cases.extend([(R-32,op,0,0,count,MAX) for op in (0,1) for count in (33,MAX)])
for _ in range(256):
    base=rng.choice(bases)
    dst,src=rng.randrange(32),rng.randrange(32)
    count=rng.randrange(33-max(dst,src))
    cases.append((base,rng.randrange(2),dst,src,count,rng.randint(-MAX,MAX)))
expected=[]
inputs=[]
for base,operation,dst,src,count,value in cases:
    memory=[rng.choice([-MAX,MAX,0,rng.randint(-99999,99999)]) for _ in range(32)]
    inputs.append(' '.join(map(str,[encode(base),operation,dst,src,count,value]+memory)))
    valid=0<=count and base+dst+max(count-1,0)<R and base+src+max(count-1,0)<R
    if valid:
        if operation==0: memory[dst:dst+count]=memory[src:src+count]
        else: memory[dst:dst+count]=[value]*count
    compare=12345
    if valid:
        compare=0
        for a,b in zip(memory[dst:dst+count],memory[src:src+count]):
            if a!=b:
                compare=-1 if a<b else 1
                break
    length_valid=0<=count and base+max(count-1,0)<R
    length=12345
    if length_valid:
        length=next((i for i,x in enumerate(memory[:count]) if x==0),count)
    expected.extend([int(valid)]+memory+[int(valid),compare,int(length_valid),length])

with tempfile.TemporaryDirectory(prefix='k3-native-string-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    source.write_text('#include "'+str(ROOT/'linux/native/lib/page.c')+'"\n'+
                      '#include "'+str(ROOT/'linux/native/lib/string.c')+'"\n'+'''
int host_number();
int map_page(int pfn) {
    int address=0; k3t_pfn_to_addr(pfn,&address);
    int *control=531441;
    control[1]=0; control[2]=address; control[3]=address;
    control[0]=2;
    control[4]=7; control[0]=1;
    return control[5];
}
int main() {
    int tests=host_number(); int row;
    for (row=0;row<tests;row++) {
        int base=host_number(); int operation=host_number();
        int destination=host_number(); int source=host_number();
        int count=host_number(); int value=host_number();
        int last=0; k3t_addr_add(base,31,&last);
        if (map_page(k3t_addr_to_pfn(base))!=0 || map_page(k3t_addr_to_pfn(last))!=0) return -1;
        int i; int address=base;
        for (i=0;i<32;i++) {
            int *cell=address; *cell=host_number();
            if (i<31) k3t_addr_add(address,1,&address);
        }
        k3t_addr_add(base,destination,&destination);
        k3t_addr_add(base,source,&source);
        if (operation==0) print(k3t_memmove(destination,source,count));
        else print(k3t_memset(destination,value,count));
        address=base;
        for (i=0;i<32;i++) {
            int *cell=address; print(*cell);
            if (i<31) k3t_addr_add(address,1,&address);
        }
        int compared=12345; int length=12345;
        print(k3t_memcmp(destination,source,count,&compared)); print(compared);
        print(k3t_strnlen(base,count,&length)); print(length);
    }
    return 0;
}
''')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--stack','2000000','-o',str(assembly)],check=True,timeout=30)
    with assembly.open('a') as stream: stream.write('\nfn_host_number:\n    trap #5\n    ret\n')
    subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,timeout=20)
    result=subprocess.run([VM,'--control','--stack','2000000','-d','-s','100000000',str(image)],
                          input=str(len(cases))+'\n'+'\n'.join(inputs)+'\n',
                          capture_output=True,text=True,timeout=60,check=False)
    assert result.returncode==0,(result.returncode,result.stdout[-2000:],result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    if actual!=expected:
        for index,(got,want) in enumerate(zip(actual,expected)):
            assert got==want,(index,cases[index//37],got,want)
        raise AssertionError(('output length',len(actual),len(expected),result.stdout[-1000:],result.stderr[-1000:]))
    assert 'r7 = 2000000\n' in result.stdout,result.stdout[-300:]
    steps=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_string: {len(cases)} native word-memory cases, {len(expected)} comparisons, {steps} guest instructions, 0 failures')
