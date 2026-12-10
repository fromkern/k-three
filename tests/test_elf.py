#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native ELF transport, genuine relocations and fail-closed parsing."""
from pathlib import Path
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import k3elf
import k3ld
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
MAX=(3**27-1)//2
class NativeELF(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory(prefix='k3-elf-');self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def run_tool(self,args,good=True):
        result=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=60,check=False)
        self.assertEqual(result.returncode==0,good,(args,result.stdout,result.stderr));return result
    def object(self,name,text):
        source=self.path/(name+'.s');obj=source.with_suffix('.k3o');source.write_text(text)
        self.run_tool([ASM,'-r',source,'-o',obj]);return obj
    def test_independent_word_serialization_and_readelf_tables(self):
        obj=self.object('values','.global _start\n_start:halt\n.align 729\nvalues:\n'+''.join(f'.word {v}\n' for v in [-MAX,-1,0,1,MAX]))
        original=k3ld.read_object(obj);encoded=k3elf.encode(original);elf=self.path/'values.o';elf.write_bytes(encoded)
        parsed=k3ld.read_object(elf)
        expected=dict(original);expected['symbols']=sorted(original['symbols'],key=lambda s:s['global'])
        self.assertEqual(parsed,expected)
        self.assertEqual(encoded,k3elf.encode(parsed))
        header=k3elf.EH.unpack_from(encoded);section=k3elf.SH.unpack_from(encoded,header[6]+64)
        self.assertEqual(encoded[section[4]+729*8:section[4]+734*8],struct.pack('<5q',-MAX,-1,0,1,MAX))
        result=self.run_tool(['readelf','-h','-S','-s',elf])
        self.assertIn('ELF64',result.stdout);self.assertIn('.note.k3.abi',result.stdout);self.assertIn('None',result.stdout)
    def test_mixed_k3o_elf_linking_relocations_and_native_execution(self):
        first=self.object('entry','.global _start\n.extern answer\n_start:li r7,#2000000\nldi r0,#0\nbrz r0,answer\nhalt\n')
        second=self.object('answer','.global answer\n.extern finish\nanswer:call finish+1\nhalt\n.word answer-1\n')
        third=self.object('finish','.global finish\nfinish:halt\nldi r0,#42\nret\n')
        elf=self.path/'answer.o';elf.write_bytes(k3elf.encode(k3ld.read_object(second)))
        for base in [2**32+3,MAX-10]:
            plain=self.path/'plain.k3b';mixed=self.path/'mixed.k3b'
            for objects,output in [([first,second,third],plain),([first,elf,third],mixed)]:
                self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',str(base),*objects,'-o',output])
            self.assertEqual(plain.read_bytes(),mixed.read_bytes())
            result=self.run_tool([VM,'--stack','2000000','-d',mixed]);self.assertIn('r0 = 42\n',result.stdout)
    def test_driver_emits_real_elf_and_linker_consumes_it(self):
        source=self.path/'answer.c';source.write_text('int answer(void){return 42;}');elf=self.path/'answer.o'
        self.run_tool([sys.executable,ROOT/'tools/k3-linux-cc','--k3-object-format=elf','-c',source,'-o',elf])
        self.assertTrue(elf.read_bytes().startswith(b'\x7fELF'));self.assertTrue(k3ld.read_object(elf)['words'])
        self.run_tool(['readelf','-h',elf])
    def test_malformed_elf_never_overwrites_existing_images(self):
        obj=self.object('bad','.global _start\n.extern target\n_start:brz r0,target\nhalt\n')
        good=k3elf.encode(k3ld.read_object(obj));header=k3elf.EH.unpack_from(good);sections=[k3elf.SH.unpack_from(good,header[6]+i*64) for i in range(7)]
        variants=[good[:10],good[:-1],good+b'garbage']
        for offset,fmt,value in [(18,'H',62),(48,'I',0),(40,'Q',2**64-1),
                (header[6]+64+24,'Q',0),(sections[3][4]+48+8,'Q',1),
                (sections[4][4],'Q',1),(sections[4][4]+8,'Q',0xffffffff00000001),
                (sections[4][4]+16,'q',MAX+1),(sections[5][4]+20,'I',9),(sections[5][4]+28,'Q',2)]:
            data=bytearray(good);struct.pack_into('<'+fmt,data,offset,value);variants.append(bytes(data))
        for index,data in enumerate(variants):
            with self.subTest(index=index):
                source=self.path/'invalid.o';image=self.path/'preserved.k3b';source.write_bytes(data);image.write_bytes(b'preserved')
                self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,source,'-o',image],False)
                self.assertEqual(image.read_bytes(),b'preserved')
if __name__=='__main__':unittest.main(verbosity=2)
