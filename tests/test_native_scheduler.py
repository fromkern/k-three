#!/usr/bin/env python3
"""Observe timer preemption between two real native C user contexts."""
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

with tempfile.TemporaryDirectory(prefix='k3-native-scheduler-') as directory:
    image,words=module.build(directory,scheduler=True)
    result=subprocess.run([VM,'--control','--stack','2000000','-d','-t','-s','2000000',str(image)],
                          capture_output=True,text=True,check=False,timeout=30)
    assert result.returncode==0,(result.returncode,result.stdout,result.stderr[-3000:])
    assert result.stdout.startswith('T27S\n'),result.stdout
    regs={int(r):int(v) for r,v in re.findall(r'^r([0-7]) = (-?\d+)$',result.stdout,re.M)}
    assert regs[0]==42 and regs[1]>=4,regs
    assert regs[4]==3**21-243 and regs[4]>2**32,regs
    trace=[(int(pc),instruction.strip(),int(asid)) for pc,instruction,asid in
           re.findall(r'^pc=(\d+)  (.*?) ; asid=(\d+) mode=user$',result.stderr,re.M)]
    assert trace and all(59049<=pc<59049+words and asid in (1,2) for pc,_,asid in trace)
    exits=[(index,asid) for index,(_,instruction,asid) in enumerate(trace) if instruction=='TRAP #0']
    assert len(exits)==2 and {asid for _,asid in exits}=={1,2},exits
    # There are no yield syscalls. Both native C loops interleave before either
    # exit; saved registers, C stacks and private counters survive each switch.
    assert all(instruction=='TRAP #0' for _,instruction,_ in trace if instruction.startswith('TRAP')),exits
    before_exit=trace[:exits[0][0]]
    switches=sum(before_exit[i][2]!=before_exit[i-1][2] for i in range(1,len(before_exit)))
    assert switches>=4,('too few observed pre-exit ASID transitions',switches)
    for asid in (1,2):
        assert sum(pc==regs[2] and task==asid for pc,_,task in trace)==2,('fault retry',asid,regs[2])
    # Guest success also requires per-task arithmetic/data checks, two recovered
    # faults, at least two preemptions per task, five-frame reclamation and a
    # fully coalesced buddy tree. A banner alone cannot satisfy this test.
    steps=int(re.search(r'status=halted steps=(\d+)',result.stdout).group(1))
print(f'test_native_scheduler: two isolated native C tasks, {regs[1]} timer preemptions, {switches} pre-exit ASID transitions, two fault retries, five-frame reclamation; {steps} guest instructions, 0 failures')
