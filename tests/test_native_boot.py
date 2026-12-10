#!/usr/bin/env python3
"""Verify actual native C user faults, high-PFN allocation and reclamation."""
from pathlib import Path
import importlib.util
import os
import re
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
spec=importlib.util.spec_from_file_location('native_boot_build',ROOT/'linux/native/boot/build.py')
module=importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

with tempfile.TemporaryDirectory(prefix='k3-native-boot-') as directory:
    image,user_words=module.build(directory)
    result=subprocess.run([VM,'--control','--stack','2000000','-d','-t','-s','2000000',str(image)],
                          capture_output=True,text=True,timeout=30,check=False)
    assert result.returncode==0,(result.returncode,result.stdout,result.stderr[-3000:])
    assert result.stdout.startswith('T27\n'),result.stdout
    regs={int(r):int(v) for r,v in re.findall(r'^r([0-7]) = (-?\d+)$',result.stdout,re.M)}
    assert regs[0]==42,result.stdout
    assert regs[4]==3**21-243 and regs[4]>2**32,regs
    assert 59049<=regs[2]<59049+user_words,regs
    assert regs[5]>0,regs
    visits=len(re.findall(r'\bpc='+str(regs[2])+r'\b',result.stderr))
    assert visits==2,('faulting instruction must be retried exactly once',visits,result.stderr[-2000:])
    assert len(re.findall(r'TRAP #2 ; asid=1 mode=user',result.stderr))==1,'missing native user-copy round trip'
    assert 'status=halted' in result.stdout,result.stdout
    # The successful HALT is reached only after C checks frame reclamation,
    # a fully coalesced buddy, one recovered fault and native sizeof(int)==1.
    # No host syscall callback supplies the page or bypasses the guest handler.
    missing=subprocess.run([VM,'--stack','2000000','-d','-s','2000000',str(image)],
                           capture_output=True,text=True,timeout=30,check=False)
    assert missing.returncode!=0 and 'r0 = 42\n' not in missing.stdout,missing.stdout
    steps=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_boot: native C user fault/retry, user-copy round trip, high physical PFNs, 3-frame reclamation, three-way coalescence, missing-device rejection; {steps} guest instructions, 0 failures')
