#!/usr/bin/env python3
"""Rejected MMIO staging must not execute using a previously valid ASID/flags."""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
probes=[
 ('k3t_write(1,1)',0),('k3t_command(4)',1),
 ('k3t_map(1,43046721,387420489,11)',1),
 ('k3t_unmap(-1,43046721)',0),('k3t_unmap(1,43046721)',1),
 ('k3t_map(-1,43046721,387420489,11)',0),
 ('k3t_map(1,43046721,387420489,11)',1),('k3t_unmap(1,43046721)',1),
 ('k3t_map(4294967295,43046721,387420489,11)',0),
 ('k3t_map(1,43046721,387420489,11)',1),('k3t_unmap(1,43046721)',1),
 ('k3t_map(1,43046721,387420489,-1)',0),
 ('k3t_map(1,43046721,387420489,11)',1),('k3t_unmap(1,43046721)',1),
 ('k3t_map(1,43046721,387420489,16)',0),
 ('k3t_map(1,43046721,387420489,11)',1),('k3t_unmap(1,43046721)',1),
 ('k3t_map(1,43046722,387420489,11)',0),
 ('k3t_map(1,43046721,387420490,11)',0),
 ('k3t_map(1,43046721,-729,11)',1),('k3t_unmap(1,43046721)',1),
 ('k3t_read(-3812798742493)',-1),('k3t_read(32)',-1),
 ('k3t_write(-3812798742493,0)',-1),('k3t_write(32,0)',-1),
 ('k3t_write(24,0)',-1),('k3t_command(3812798742493)',0),
 ('k3t_write(1,4294967295)',-1),('k3t_read(1)',1),
 ('k3t_write(1,-1)',-1),('k3t_read(1)',1),
 ('k3t_write(4,-1)',-1),('k3t_read(4)',11),
 ('k3t_map(1,43046721,-729,9)',1),
 ('k3t_translate(1,43046721,9,&out)',1),('out',-729),
 ('k3t_translate(1,43046721+728,9,&out)',1),('out',-1),
 ('k3t_translate(1,43046721,10,&out)',0),('out',-1),
 ('k3t_translate(1,43046721,11,&out)',0),('out',-1),
 ('k3t_translate(1,43046721,12,&out)',0),('out',-1),
 ('k3t_translate(1,43046721,0,&out)',0),('out',-1),
 ('k3t_translate(-1,43046721,9,&out)',0),('out',-1),
 ('k3t_translate(4294967295,43046721,9,&out)',0),('out',-1),
 ('k3t_translate(1,43046721,9,0)',0),('out',-1),
 ('k3t_map(1,43046721+729,531441,11)',1),
 ('k3t_translate(1,43046721+729,9,&out)',0),('out',-1),
 ('k3t_map(1,43046721+1458,7290,3)',1),
 ('k3t_translate(1,43046721+1458,9,&out)',0),('out',-1),
 ('k3t_translate(1,43046721+1458,1,&out)',1),('out',7290),
 ('k3t_map(1,43046721+2187,5832,11)',1),
 ('k3t_translate(1,43046721+2187+168,9,&out)',0),('out',7290),
 ('k3t_translate(1,43046721+2187,9,&out)',1),('out',5832),
 ('k3t_translate(1,43046721+2916,9,&out)',0),('out',5832),
 ('k3t_command(6)',1)]
with tempfile.TemporaryDirectory(prefix='k3-native-control-') as directory:
    scratch=Path(directory)
    source,assembly,image=(scratch/name for name in ('probe.c','probe.s','probe.k3b'))
    source.write_text('#include "'+str(ROOT/'linux/native/lib/control.c')+'"\nint main(){ int out=12345;\n'+
                      ''.join(f'print({call});\n' for call,_ in probes)+'return 0;\n}\n')
    subprocess.run([sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                    '--stack','2000000','-o',str(assembly)],check=True,timeout=30)
    subprocess.run([ASM,'--base','1000000',str(assembly),'-o',str(image)],check=True,timeout=20)
    result=subprocess.run([VM,'--control','--stack','2000000','-d',str(image)],
                          capture_output=True,text=True,check=False,timeout=30)
    assert result.returncode==0,(result.returncode,result.stdout,result.stderr)
    actual=[int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+',line)]
    expected=[value for _,value in probes]
    assert actual==expected,(actual,expected,result.stdout[-1000:])
    assert 'r7 = 2000000\n' in result.stdout,result.stdout[-300:]
    # Sparse observation must not change execution. Exercise a hash
    # collision, duplicate entry, both address-space endpoints and limits.
    watch = [0, 3**27-1, 1001024, 1000000, 1000000]
    options = [arg for pc in watch for arg in ('--trace-pc', str(pc))]
    traced = subprocess.run([VM,'--control','--stack','2000000','-d',*options,str(image)],
                            capture_output=True,text=True,check=True,timeout=30)
    assert traced.stdout == result.stdout
    records = [dict(item.split('=') for item in line.split()) for line in traced.stderr.splitlines()]
    assert records[0]['fetched']=='1' and records[0]['pc']=='1000000'
    indices = [int(row['fetched']) for row in records]
    assert indices == sorted(set(indices))
    assert all(int(row['pc']) in watch for row in records)
    for bad in (['--trace-pc','-1'], ['--trace-pc',str(3**27)],
                ['--trace-pc','1x'], ['--trace-pc','0','-t']):
        reject = subprocess.run([VM,*bad,str(image)],capture_output=True,timeout=10)
        assert reject.returncode == 1, bad
print(f'test_native_control: {len(probes)} native control value comparisons, rejected-ASID/flags state preservation, 0 failures')
