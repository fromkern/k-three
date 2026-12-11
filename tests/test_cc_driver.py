#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Validate real native compiler-driver stages, dependencies and failures."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
DRIVER=ROOT/'tools/k3-linux-cc'
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativeCompilerDriver(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='k3-driver-test-');self.path=Path(self.temporary.name)
    def tearDown(self):self.temporary.cleanup()
    def run_tool(self,command,success=True,**kwargs):
        result=subprocess.run(command,capture_output=True,text=True,timeout=60,check=False,**kwargs)
        self.assertEqual(result.returncode==0,success,(command,result.stdout,result.stderr));return result
    def cc(self,*args,**kwargs):return self.run_tool([sys.executable,str(DRIVER),*map(str,args)],**kwargs)
    def test_honest_identity_and_native_preprocessor_capabilities(self):
        self.assertEqual(self.cc('-dumpmachine').stdout.strip(),'k3-unknown-linux-t27')
        capabilities=json.loads(self.cc('--k3-capabilities').stdout)
        self.assertTrue(capabilities['elf']);self.assertFalse(capabilities['elf_kernel_abi']);self.assertFalse(capabilities['kernel_ready'])
        self.assertEqual(self.cc('-print-file-name=plugin').stdout.strip(),'plugin')
        self.assertTrue(Path(self.cc('-print-file-name=include').stdout.strip()).is_dir())
        assembler=self.cc('-Wa,--version','-c','-x','assembler-with-cpp',os.devnull,'-o',os.devnull)
        self.assertEqual(assembler.stdout.strip(),'K3 assembler 0.1.0')
        linker=self.run_tool([sys.executable,str(ROOT/'tools/k3-linux-ld'),'--version'])
        self.assertEqual(linker.stdout.strip(),'K3 linker 0.1.0')
        source='''#if defined(__GNUC__) || defined(__clang__) || defined(__x86_64__)
#error host compiler identity leaked
#endif
#if __has_builtin(__builtin_bswap32) || __has_attribute(aligned)
#error host backend capabilities leaked
#endif
#if __K3_WORD_TRITS__ != 27 || __STDC_HOSTED__ != 0 || __STDC_VERSION__ != 201112L
#error wrong native profile
#endif
#if defined(__STDC_UTF_16__) || defined(__STDC_UTF_32__) || defined(__STDC_EMBED_FOUND__)
#error host optional type features leaked
#endif
#if __STDC_NO_ATOMICS__ != 1 || __STDC_NO_VLA__ != 1
#error unsupported native language features advertised
#endif
__SIZE_TYPE__ native;
'''
        self.assertIn('unsigned long native;',self.cc('-E','-P','-xc','-',input=source).stdout)
    def test_native_objects_dependencies_linking_and_execution(self):
        header=self.path/'value.h';header.write_text('#define ANSWER 41\n')
        source=self.path/'answer.c';source.write_text('#include "value.h"\nint answer(void){return 1+({int n=ANSWER;n;});}\n')
        obj=self.path/'answer.o';dep=self.path/'answer.d'
        self.cc('-c','-O2','-ffreestanding','-I',self.path,'-MMD','-MP','-MF',dep,source,'-o',obj)
        data=json.loads(obj.read_text());self.assertEqual(data['format'],'K3O')
        self.assertTrue(any(x['name']=='fn_answer' and x['global'] for x in data['symbols']))
        self.assertIn(str(header),dep.read_text());self.assertIn(str(obj),dep.read_text())
        entry=self.path/'entry.s';entry.write_text('.global _start\n.extern fn_answer\n_start: li r7,#2000000\ncall fn_answer\nhalt\n')
        startup=self.path/'entry.o';image=self.path/'image.k3b'
        self.cc('-x','assembler','-c',entry,'-o',startup)
        self.run_tool([sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',ASM,'--base',str((3**27-1)//2-10),str(startup),str(obj),'-o',str(image)])
        result=self.run_tool([VM,'--stack','2000000','-d',str(image)])
        self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
    def test_assembly_preprocessing_stdin_and_macro_dumps(self):
        assembly=self.path/'unit.s'
        self.cc('-S','-xc','-','-o',assembly,input='int answer(void){return 42;}')
        self.assertIn('fn_answer:',assembly.read_text());self.assertNotIn('_start:',assembly.read_text())
        obj=self.path/'asm.o';dep=self.path/'asm.d'
        self.cc('-x','assembler-with-cpp','-c','-','-DVALUE=42',f'-Wp,-MMD,{dep}','-o',obj,
                input='.global answer\nanswer: li r0,#VALUE\n ret\n')
        self.assertEqual(json.loads(obj.read_text())['words'][1],42)
        macros=self.cc('-E','-dM','-x','c','-',input='').stdout
        self.assertIn('#define __K3_WORD_TRITS__ 27',macros)
        self.assertNotIn('#define __GNUC__',macros)
        self.cc('-c','-x','c','-','-o',os.devnull,input='int valid(void){return 42;}')
    def test_infers_native_assembly_and_preprocessed_c_extensions(self):
        source=self.path/'unit.S';source.write_text('#define ANSWER 42\n.section .text\n.global answer\nanswer: li r0,#ANSWER\nret\n')
        obj=self.path/'unit.o';self.cc('-c','--k3-object-format=elf-sections',source,'-o',obj)
        self.assertTrue(obj.read_bytes().startswith(b'\x7fELF'))
        source=self.path/'unit.s';source.write_text('.global answer\nanswer: li r0,#42\nret\n')
        self.cc('-c',source,'-o',obj);self.assertEqual(json.loads(obj.read_text())['words'][1],42)
        source=self.path/'unit.i';source.write_text('int answer(void){return 42;}')
        self.cc('-c','-Wall','-Werror',source,'-o',obj)
        self.assertEqual(json.loads(obj.read_text())['format'],'K3O')
    def test_failures_preserve_objects_and_dependency_outputs(self):
        source=self.path/'unit.c';obj=self.path/'unit.o';dep=self.path/'unit.d'
        for options,text in [(['-fsanitize=address'],'int f(void){return 42;}'),
                             (['-fshort-wchar'],'int f(void){return 42;}'),
                             (['-fstack-protector'],'int f(void){return 42;}'),
                             (['-D__GNUC__=12'],'int f(void){return 42;}'),
                             ([], 'int f(void){return unknown;}'),
                             ([], '#include <missing.h>\nint f(void){return 42;}'),
                             ([], 'int f(void){return 42;}')]:
            source.write_text(text);obj.write_text('preserved-object');dep.write_text('preserved-deps')
            destination=dep if text!='int f(void){return 42;}' or options else self.path/'missing/dep.d'
            self.cc('-c',source,'-o',obj,'-MF',destination,*options,success=False)
            self.assertEqual(obj.read_text(),'preserved-object');self.assertEqual(dep.read_text(),'preserved-deps')
        self.cc(source,'-o',obj,success=False)
        self.assertEqual(obj.read_text(),'preserved-object')
if __name__=='__main__':unittest.main(verbosity=2)
