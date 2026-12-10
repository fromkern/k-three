#!/usr/bin/env python3
"""Model permission-preflighted native user copies through supervisor aliases."""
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
WINDOW=3**17
BUSY_PA=3**15
rng=random.Random(271009)
def encode(value): return value if value<=MAX else value-R
bases=[0,3**16-16,(2**32//729+1)*729-16,MAX-15,R-32]
cases=[]
for user in bases:
    for direction in (0,1):
        for flags,second,present,kflags,busy in [(11,11,1,3,0),(9,9,1,3,0),
              (10,10,1,3,0),(3,3,1,3,0),(11,11,0,3,0),(11,11,1,3,1),
              (11,11,1,1,0),(11,11,1,2,0),(11,0,1,3,0)]:
            cases.append((user,1594323,direction,32,1,flags,second,present,kflags,busy))
for _ in range(128):
    user=rng.choice(bases)
    kernel=rng.choice([0,1594323,MAX-15,R-32])
    if kernel==user: kernel=1594323
    cases.append((user,kernel,rng.randrange(2),rng.randrange(33),
                  rng.choice([1,1,1,0,-1,2,4294967295]),
                  rng.choice([0,1,2,3,9,10,11,12,13,15]),
                  rng.choice([0,3,9,10,11,13]),rng.randrange(2),
                  rng.choice([0,1,2,3]),rng.randrange(2)))
for direction in (0,1):
    for count in (-MAX,-1,0,33,MAX):
        cases.append((R-32,1594323,direction,count,1,11,11,1,3,0))
        cases.append((bases[1],R-32,direction,33,1,11,11,1,3,0))
expected=[]
inputs=[]
for user,kernel,direction,count,asid,flags,second,present,kflags,busy in cases:
    user_data=[rng.choice([-MAX,MAX,0,rng.randint(-99999,99999)]) for _ in range(32)]
    kernel_data=[rng.choice([-MAX,MAX,0,rng.randint(-99999,99999)]) for _ in range(32)]
    inputs.append(' '.join(map(str,[encode(user),encode(kernel),direction,count,asid,
                                    flags,second,present,kflags,busy]+user_data+kernel_data)))
    valid=count>=0 and user+max(count-1,0)<R and kernel+max(count-1,0)<R and asid==1
    needed=2 if direction else 1
    if count>0:
        for offset in range(min(count,33)):
            page_flags=flags
            if (user+offset)//729!=user//729:
                if not present: valid=False
                page_flags=second
            if (page_flags & (8|needed))!=(8|needed): valid=False
        if not kflags & (1 if direction else 2): valid=False
        if busy: valid=False
    if count<0: residual=-1
    elif count==0: residual=0
    elif valid:
        residual=0
        if direction: user_data[:count]=kernel_data[:count]
        else: kernel_data[:count]=user_data[:count]
    else: residual=count
    expected.extend([residual]+user_data+kernel_data+[int(busy),BUSY_PA if busy else 12345,0])
# Endpoints lie in ordinary RAM, but the middle crosses physical MMIO.
# Complete preflight must reject both directions before touching any buffer.
expected.extend([230,230]+[7]*230+[0,12345])
expected.extend([1,1,7,0,12345])

with tempfile.TemporaryDirectory(prefix='k3-native-uaccess-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    source.write_text(''.join('#include "'+str(ROOT/'linux/native/lib'/name)+'"\n'
                             for name in ('page.c','string.c','control.c','uaccess.c'))+'''
int host_number();
int force_map(int asid,int pfn,int physical,int flags) {
    int va=0; int pa=0;
    k3t_pfn_to_addr(pfn,&va); k3t_pfn_to_addr(physical,&pa);
    k3t_unmap(asid,va);
    return k3t_map(asid,va,pa,flags);
}
int protect(int pfn,int flags) {
    int address=0; k3t_pfn_to_addr(pfn,&address);
    k3t_write(1,0); k3t_write(2,address); k3t_write(4,flags);
    return k3t_command(3);
}
int main() {
    k3t_write(1,1); if (k3t_command(4)==0) return -1;
    int tests=host_number(); int row;
    for (row=0;row<tests;row++) {
        int user=host_number(); int kernel=host_number();
        int direction=host_number(); int count=host_number(); int asid=host_number();
        int flags=host_number(); int second=host_number(); int present=host_number();
        int kflags=host_number(); int busy=host_number();
        int user_last=0; int kernel_last=0;
        k3t_addr_add(user,31,&user_last); k3t_addr_add(kernel,31,&kernel_last);
        int up=k3t_addr_to_pfn(user); int ul=k3t_addr_to_pfn(user_last);
        int kp=k3t_addr_to_pfn(kernel); int kl=k3t_addr_to_pfn(kernel_last);
        if (force_map(0,up,10460353103,3)==0 || force_map(1,up,10460353103,flags)==0) return -2;
        if (ul!=up) {
            if (force_map(0,ul,10460353104,3)==0) return -3;
            int last_va=0; k3t_pfn_to_addr(ul,&last_va); k3t_unmap(1,last_va);
            if (present!=0 && k3t_map(1,last_va,-72171,second)==0) return -4;
        }
        if (force_map(0,kp,10460353003,3)==0) return -5;
        if (kl!=kp && force_map(0,kl,10460353004,3)==0) return -6;
        int i; int address=user;
        for (i=0;i<32;i++) {
            int *cell=address; *cell=host_number();
            if (i<31) k3t_addr_add(address,1,&address);
        }
        address=kernel;
        for (i=0;i<32;i++) {
            int *cell=address; *cell=host_number();
            if (i<31) k3t_addr_add(address,1,&address);
        }
        if (protect(kp,kflags)==0 || (kl!=kp && protect(kl,kflags)==0)) return -7;
        if (busy!=0 && k3t_map(0,129140163,14348907,3)==0) return -8;
        int frames=k3t_read(24);
        if (direction!=0) print(k3t_copy_to_user(asid,user,kernel,count));
        else print(k3t_copy_from_user(kernel,asid,user,count));
        if (protect(kp,3)==0 || (kl!=kp && protect(kl,3)==0)) return -9;
        address=user;
        for (i=0;i<32;i++) {
            int *cell=address; print(*cell);
            if (i<31) k3t_addr_add(address,1,&address);
        }
        address=kernel;
        for (i=0;i<32;i++) {
            int *cell=address; print(*cell);
            if (i<31) k3t_addr_add(address,1,&address);
        }
        int physical=12345;
        print(k3t_translate(0,129140163,1,&physical)); print(physical);
        print(k3t_read(24)-frames);
        if (busy!=0 && k3t_unmap(0,129140163)==0) return -10;
    }
    if (force_map(0,2187,10460353003,3)==0 || force_map(1,59049,8,11)==0) return -11;
    int *hole_buffer=1594323;
    int h;
    for (h=0;h<230;h++) hole_buffer[h]=7;
    print(k3t_copy_from_user(1594323,1,43046821,230));
    print(k3t_copy_to_user(1,43046821,1594323,230));
    for (h=0;h<230;h++) print(hole_buffer[h]);
    int physical=12345;
    print(k3t_translate(0,129140163,1,&physical)); print(physical);
    if (force_map(1,59049,10460353103,11)==0) return -12;
    k3t_write(20,k3t_read(23));
    if (k3t_command(8)==0) return -13;
    print(k3t_copy_from_user(1594323,1,43046721,1));
    print(k3t_copy_to_user(1,43046721,1594323,1));
    print(hole_buffer[0]);
    k3t_write(20,67108864);
    if (k3t_command(8)==0) return -14;
    physical=12345;
    print(k3t_translate(0,129140163,1,&physical)); print(physical);
    return 0;
}
''')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--stack','2000000','-o',str(assembly)],check=True,timeout=30)
    with assembly.open('a') as stream: stream.write('\nfn_host_number:\n trap #5\n ret\n')
    subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,timeout=20)
    result=subprocess.run([VM,'--control','--stack','2000000','-d','-s','100000000',str(image)],
                          input=str(len(cases))+'\n'+'\n'.join(inputs)+'\n',
                          capture_output=True,text=True,timeout=60,check=False)
    assert result.returncode==0,(result.returncode,result.stdout[-2000:],result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    if actual!=expected:
        for index,(got,want) in enumerate(zip(actual,expected)):
            assert got==want,(index,cases[index//68] if index//68<len(cases) else 'MMIO hole',got,want)
        raise AssertionError(('output length',len(actual),len(expected),result.stdout[-1000:]))
    assert 'r7 = 2000000\n' in result.stdout,result.stdout[-300:]
    steps=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_uaccess: {len(cases)+4} native user-copy cases (including 2 MMIO-hole and 2 mapping-quota cases), {len(expected)} comparisons, {steps} guest instructions, 0 failures')
