#!/usr/bin/env python3
"""Independent binary64 protocol model for actual native T27 guest helpers."""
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
MASK32=2**32-1
MASK64=2**64-1
NORMAL=3**13
OUTS=[NORMAL,MAX-100,R-32]
SOURCES=[0,NORMAL+100,MAX-3,R-8]
ENCODE=NORMAL+200
SHIFTS=[-MAX,-1,0,1,7,16,31,32,33,63,64,MAX]
def encode(value): return value if value<=MAX else value-R
def limbs(value): return [value&MASK32,value>>32]
def valid(low,high): return 0<=low<=MASK32 and 0<=high<=MASK32
rng=random.Random(276432)
values=[0,1,MASK32,2**32,2**63-1,2**63,MASK64-1,MASK64]
cases=[]
for a in values:
    for b in values:
        index=len(cases)
        cases.append((*limbs(a),*limbs(b),SHIFTS[index%len(SHIFTS)],index%2,
                      [rng.randrange(256) for _ in range(8)]))
for index in range(128):
    a=rng.getrandbits(64)
    b=1 if index%16==0 else rng.getrandbits(64)
    cases.append((*limbs(a),*limbs(b),rng.choice(SHIFTS),rng.randrange(2),
                  [rng.randrange(256) for _ in range(8)]))
for index in range(16):
    parts=limbs(rng.getrandbits(64))+limbs(rng.getrandbits(64))
    parts[index%4]=[-1,2**32,-MAX,MAX][index//4]
    cases.append((*parts,32,index%2,[rng.randrange(256) for _ in range(8)]))
for index in range(32):
    octets=[rng.randrange(256) for _ in range(8)]
    endian=index%2
    if index%4==0: endian=-1
    elif index%4==1: endian=2
    else: octets[index%8]=rng.choice([-1,256,MAX])
    cases.append((*limbs(rng.getrandbits(64)),*limbs(rng.getrandbits(64)),1,endian,octets))
expected=[]
inputs=[]
for index,(al,ah,bl,bh,shift,endian,octets) in enumerate(cases):
    out=OUTS[index%3]; source=SOURCES[(index//3)%len(SOURCES)]
    inputs.append(' '.join(map(str,[al,ah,bl,bh,shift,endian,encode(out),encode(source)]+octets)))
    av,bv=valid(al,ah),valid(bl,bh)
    a,b=al+(ah<<32),bl+(bh<<32)
    def pair(ok,value=0): expected.extend([int(ok)]+(limbs(value&MASK64) if ok else [12345,12345]))
    for result in (a+b,a-b,a*b,a&b,a|b,a^b): pair(av and bv,result)
    pair(av,(~a)&MASK64)
    pair(av,(a<<shift)&MASK64 if 0<=shift<64 else 0)
    pair(av,a>>shift if 0<=shift<64 else 0)
    expected.extend([int(av and bv),(-1 if a<b else 1 if a>b else 0) if av and bv else 12345])
    if av and bv:
        quotient,remainder=divmod(a,b) if b else (0,a)
        expected.extend([1]+limbs(quotient)+limbs(remainder))
    else: expected.extend([0]+[12345]*4)
    encoded=av and endian in (0,1)
    expected.append(int(encoded))
    expected.extend(list(a.to_bytes(8,'little' if endian==0 else 'big')) if encoded else [777]*8)
    decoded=endian in (0,1) and all(0<=cell<=255 for cell in octets)
    value=int.from_bytes(bytes(octets),'little' if endian==0 else 'big') if decoded else 0
    pair(decoded,value)
    pair(encoded,a)
# Namespace-invalid output/source/destination spans reject before access.
expected.extend([0,0,0,0,0,0,0]+[777]*8+[12345]*4+[1,1,42,0])

with tempfile.TemporaryDirectory(prefix='k3-native-u64-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    binary_calls=['add','sub','mul','and','or','xor']
    source.write_text(''.join('#include "'+str(ROOT/'linux/native/lib'/name)+'"\n'
                             for name in ('page.c','control.c','u64.c'))+'''
int host_number();
int reset(int address,int cells,int value) {
    int i;
    for (i=0;i<cells;i++) {
        int *p=address; *p=value;
        if (i<cells-1) k3t_addr_add(address,1,&address);
    }
    return 0;
}
int report(int result,int address,int cells) {
    print(result);
    int i;
    for (i=0;i<cells;i++) {
        int *p=address; print(*p);
        if (i<cells-1) k3t_addr_add(address,1,&address);
    }
    return 0;
}
int main() {
    int cut=0; k3t_pfn_to_addr(k3t_addr_to_pfn(3812798742493),&cut);
    if (k3t_map(0,1594323,1594323,3)==0 || k3t_map(0,cut,cut,3)==0 || k3t_map(0,-729,-729,3)==0) return -1;
    int tests=host_number(); int row;
    for (row=0;row<tests;row++) {
        int al=host_number(); int ah=host_number(); int bl=host_number(); int bh=host_number();
        int shift=host_number(); int endian=host_number(); int *out=host_number(); int source=host_number();
        int i; int address=source;
        for (i=0;i<8;i++) {
            int *cell=address; *cell=host_number();
            if (i<7) k3t_addr_add(address,1,&address);
        }
'''+''.join(f'        reset(out,4,12345); report(k3t_u64_{name}(al,ah,bl,bh,out),out,2);\n'
            for name in binary_calls)+'''
        reset(out,4,12345); report(k3t_u64_not(al,ah,out),out,2);
        reset(out,4,12345); report(k3t_u64_shl(al,ah,shift,out),out,2);
        reset(out,4,12345); report(k3t_u64_shr(al,ah,shift,out),out,2);
        reset(out,4,12345); report(k3t_u64_compare(al,ah,bl,bh,out),out,1);
        reset(out,4,12345); report(k3t_u64_divmod(al,ah,bl,bh,out),out,4);
        reset(1594523,8,777);
        report(k3t_u64_store_octets(al,ah,1594523,endian),1594523,8);
        reset(out,4,12345); report(k3t_u64_load_octets(source,endian,out),out,2);
        reset(out,4,12345); report(k3t_u64_load_octets(1594523,endian,out),out,2);
    }
    reset(-8,8,777);
    reset(1594323,4,12345);
    print(k3t_u64_add(0,0,0,0,-1));
    print(k3t_u64_divmod(1,0,1,0,-3));
    print(k3t_u64_load_octets(-7,0,1594323));
    print(k3t_u64_store_octets(0,0,-7,0));
    print(k3t_u64_not(0,0,0));
    print(k3t_u64_compare(0,0,0,0,0));
    print(k3t_u64_load_octets(0,0,0));
    int end=-8; int e;
    for(e=0;e<8;e++) {
        int *p=end; print(*p);
        if(e<7) k3t_addr_add(end,1,&end);
    }
    int *saved=1594323;
    for(e=0;e<4;e++) print(saved[e]);
    print(k3t_u64_store_octets(42,0,0,0));
    report(k3t_u64_load_octets(0,0,1594323),1594323,2);
    return 0;
}
''')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--stack','2000000','--u32-runtime',str(ROOT/'runtime/u32.s'),'-o',str(assembly)],
                   check=True,timeout=30)
    with assembly.open('a') as stream: stream.write('\nfn_host_number:\n trap #5\n ret\n')
    subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,timeout=20)
    result=subprocess.run([VM,'--control','--stack','2000000','-d','-s','100000000',str(image)],
                          input=str(len(cases))+'\n'+'\n'.join(inputs)+'\n',
                          capture_output=True,text=True,timeout=60,check=False)
    assert result.returncode==0,(result.returncode,result.stdout[-2000:],result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    if actual!=expected:
        for index,(got,want) in enumerate(zip(actual,expected)):
            assert got==want,(index,cases[index//49] if index//49<len(cases) else 'namespace rejection',got,want)
        raise AssertionError(('output length',len(actual),len(expected),result.stdout[-1000:]))
    assert 'r7 = 2000000\n' in result.stdout,result.stdout[-300:]
    steps=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_u64: {len(cases)} binary64/codec vectors, {len(expected)} comparisons, 4 namespace/3 null-output rejections and zero-address round trip, {steps} guest instructions, 0 failures')
