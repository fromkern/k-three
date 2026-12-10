#!/usr/bin/env python3
"""Check actual T27 bitmap guest execution against independent trit arrays."""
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
MAX=(3**27-1)//2
rng=random.Random(27303)

def encode(trits):
    return sum(t*3**i for i,t in enumerate(trits))

def decode(word):
    trits=[]
    for _ in range(27):
        remainder=word%3
        if remainder==2: remainder=-1
        trits.append(remainder)
        word=(word-remainder)//3
    assert word==0
    return trits

cases=[]
for state in (-1,0,1):
    for slot in (-1,0,1,13,26,27):
        for initial in (-MAX,0,MAX):
            cases.append((108,26,state,25,5,3,slot,[initial]*4))
for _ in range(512):
    cases.append((rng.randrange(-1,109),rng.randrange(-1,110),rng.randrange(-2,3),
                  rng.randrange(-1,110),rng.randrange(-1,12),rng.choice([-1,0,1,3,9,27]),
                  rng.randrange(-1,28),[encode([rng.randrange(-1,2) for _ in range(27)]) for _ in range(4)]))
expected=[]
for cells,index,state,start,count,alignment,slot,words in cases:
    trits=sum((decode(w) for w in words),[])
    valid_slot=0<=slot<27
    expected += [int(valid_slot),trits[slot] if valid_slot else 12345]
    valid_index=0<=index<cells
    expected += [int(valid_index),trits[index] if valid_index else 12345]
    set_valid=valid_index and -1<=state<=1
    if set_valid: trits[index]=state
    expected += [int(set_valid)]+[encode(trits[i:i+27]) for i in range(0,108,27)]
    range_valid=0<=start<=cells and 0<=count<=cells-start and -1<=state<=1
    if range_valid: trits[start:start+count]=[state]*count
    expected += [int(range_valid)]+[encode(trits[i:i+27]) for i in range(0,108,27)]
    expected += [trits[:cells].count(s) if cells>=0 else -1 for s in (0,1,-1)]
    if cells<0 or start<0: next_zero=-1
    else: next_zero=next((i for i in range(start,cells) if trits[i]==0),cells)
    if cells<0 or start<0 or count<0 or alignment<=0: area=-1
    else:
        area=cells
        for candidate in range(start,cells+1):
            if candidate%alignment==0 and candidate+count<=cells and all(t==0 for t in trits[candidate:candidate+count]):
                area=candidate
                break
    expected += [next_zero,area]

with tempfile.TemporaryDirectory(prefix='k3-native-bitmap-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    source.write_text('#include "'+str(ROOT/'linux/native/lib/bitmap.c')+'"\n'+'''
int host_number();
int main() {
    int tests=host_number(); int row;
    for (row=0; row<tests; row++) {
        int cells=host_number(); int index=host_number(); int state=host_number();
        int start=host_number(); int count=host_number(); int alignment=host_number(); int slot=host_number();
        int map[4]; int i;
        for (i=0;i<4;i++) map[i]=host_number();
        int output=12345;
        print(k3t_trit_get(map[0],slot,&output)); print(output);
        output=12345;
        print(k3t_map_get(map,cells,index,&output)); print(output);
        print(k3t_map_set(map,cells,index,state));
        for (i=0;i<4;i++) print(map[i]);
        print(k3t_map_range(map,cells,start,count,state));
        for (i=0;i<4;i++) print(map[i]);
        print(k3t_map_count(map,cells,0)); print(k3t_map_count(map,cells,1)); print(k3t_map_count(map,cells,-1));
        print(k3t_map_find_next_zero(map,cells,start));
        print(k3t_map_find_zero_area(map,cells,start,count,alignment));
    }
    return 0;
}
''')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--stack','2000000','-o',str(assembly)],check=True,timeout=30)
    with assembly.open('a') as stream: stream.write('\nfn_host_number:\n    trap #5\n    ret\n')
    subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,timeout=20)
    data=str(len(cases))+'\n'+''.join(' '.join(map(str,case[:7]+tuple(case[7])))+'\n' for case in cases)
    result=subprocess.run([VM,'--stack','2000000','-d','-s','100000000',str(image)],
                          input=data,capture_output=True,text=True,check=False,timeout=60)
    assert result.returncode==0,(result.returncode,result.stdout[-1500:],result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    if actual!=expected:
        for i,(got,want) in enumerate(zip(actual,expected)):
            assert got==want,(i,cases[i//19],got,want)
        raise AssertionError(('output length',len(actual),len(expected)))
    assert 'r7 = 2000000\n' in result.stdout,result.stdout[-300:]
    executed=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_bitmap: {len(cases)} native trit-map cases, {len(expected)} comparisons, {executed} guest instructions, 0 failures')
