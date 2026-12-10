#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build the native C MMU/allocator prerequisite probe, not an upstream kernel."""
from pathlib import Path
import argparse
import os
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[3]
HERE=Path(__file__).resolve().parent

def build(output, cc=None, assembler=None, scheduler=False, relocatable=True):
    output=Path(output).resolve()
    output.mkdir(parents=True,exist_ok=True)
    cc=cc or os.environ.get('K3CC',str(ROOT/'build/k3cc'))
    assembler=assembler or os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
    def compile_c(source,target,library=False,separate=False):
        command=[sys.executable,str(ROOT/'tools/k3native.py'),str(source),
                 '--compiler',cc,'--stack','10935','-o',str(target)]
        if library: command.append('--library')
        if relocatable: command.append('--link-symbols')
        if separate: command.append('-DK3_NATIVE_SEPARATE_BUILD=1')
        subprocess.run(command,check=True,timeout=30)
    user_asm=output/'user.s'
    compile_c(HERE/('preempt_user.c' if scheduler else 'user.c'),user_asm)
    with user_asm.open('a') as stream:
        stream.write('''
fn_k3t_user_trap:
    mov r2,r0
    mov r0,r1
    brz r2,user_exit
    subi r2,#1
    brz r2,user_write
    subi r2,#1
    brz r2,user_buffer
    trap #99
    ret
user_exit:
    trap #0
    ret
user_write:
    trap #1
    ret
user_buffer:
    trap #2
    ret
''')
    user_image=output/'user.k3'
    subprocess.run([assembler,'--base','59049',str(user_asm),'-o',str(user_image)],check=True,timeout=20)
    words=[int(line.strip()) for line in user_image.read_text().splitlines()
           if line.strip() and not line.lstrip().startswith((';','@'))]
    if not 0<len(words)<=729: raise ValueError('user image does not fit one protection page')
    kernel_asm=output/'kernel.s'
    compile_c(HERE/('scheduler.c' if scheduler else 'kernel.c'),kernel_asm,True,relocatable)
    entry=output/'entry.s'
    entry_text='''; SPDX-License-Identifier: GPL-2.0-only
; Native C prerequisite harness; NOT upstream Linux.
image_start:
    li r7,#2000000
    li r0,kernel_trap
    setvec r0
    li r0,user_blob
    li r1,#'''+str(len(words))+'''
    li r2,image_start
    li r4,image_end
    call fn_k3t_kernel_boot
    halt
kernel_trap:
    push r0
    push r1
    push r2
    push r3
    push r4
    push r5
    push r6
    mov r0,r7
    call fn_k3t_dispatch
    brz r0,resume_user
    subi r0,#1
    brnz r0,kernel_failed
    li r1,g_k3t_fault_saved_pc
    load r2,[r1]
    li r1,g_k3t_code_pfn
    load r4,[r1]
    li r1,g_k3t_baseline_frames
    load r5,[r1]
'''+('    li r1,g_k3t_timer_switches\n    load r1,[r1]\n' if scheduler else '')+'''
    ldi r0,#42
    halt
kernel_failed:
    addi r0,#1
    halt
resume_user:
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    eret
user_blob:
'''+''.join(f'    .word {word}\n' for word in words)
    image=output/'native-boot.k3b'
    if relocatable:
        declarations=['image_end','fn_k3t_kernel_boot','fn_k3t_dispatch',
                      'g_k3t_fault_saved_pc','g_k3t_code_pfn','g_k3t_baseline_frames']
        if scheduler: declarations.append('g_k3t_timer_switches')
        entry_text='.global image_start\n'+''.join('.extern '+name+'\n' for name in declarations)+entry_text
        entry.write_text(entry_text)
        objects=[]
        def assemble_object(source):
            obj=source.with_suffix('.k3o')
            subprocess.run([assembler,'-r',str(source),'-o',str(obj)],check=True,timeout=20)
            objects.append(obj)
        assemble_object(entry); assemble_object(kernel_asm)
        for name in ('page','bitmap','buddy','string','control','uaccess'):
            assembly=output/(name+'.s')
            compile_c(HERE.parent/'lib'/(name+'.c'),assembly,True)
            assemble_object(assembly)
        end=output/'end.s'
        end.write_text('.global image_end\nimage_end:\n')
        assemble_object(end)
        subprocess.run([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',assembler,
                        '--base','1000000','--entry','image_start','--map',str(output/'native-boot.map.json'),
                        '-o',str(image)]+list(map(str,objects)),check=True,timeout=30)
    else:
        entry.write_text(entry_text+'.include "'+str(kernel_asm)+'"\nimage_end:\n')
        subprocess.run([assembler,'--base','1000000','-b',str(entry),'-o',str(image)],check=True,timeout=20)
    return image,len(words)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'build/native-boot')
    parser.add_argument('--scheduler',action='store_true',help='two timer-preempted native C tasks')
    parser.add_argument('--monolithic',action='store_true',help='compile one reference assembly unit instead of K3O modules')
    args=parser.parse_args()
    image,words=build(args.output,scheduler=args.scheduler,relocatable=not args.monolithic)
    print(f'{image} (separate native user image: {words} words)')
