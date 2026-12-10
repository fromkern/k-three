#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native wide literals and explicit UTF-16 format conversion oracles."""
from pathlib import Path
import os
import random
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
DRIVER=ROOT/'tools/k3-linux-cc'
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
MAX=(3**27-1)//2
class NativeWide(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory(prefix='k3-wide-');self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def run_tool(self,args,good=True):
        result=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=90,check=False)
        self.assertEqual(result.returncode==0,good,(args,result.stdout,result.stderr));return result
    def execute(self,text,utf16=False):
        source=self.path/'unit.c';obj=self.path/'unit.o';source.write_text(text)
        self.run_tool([sys.executable,DRIVER,'-c','-I',ROOT/'linux/native/include',source,'-o',obj])
        objects=[obj]
        if utf16:
            lib=self.path/'utf16.o';self.run_tool([sys.executable,DRIVER,'-c','-I',ROOT/'linux/native/include',ROOT/'linux/native/lib/utf16.c','-o',lib]);objects.append(lib)
        entry=self.path/'entry.s';entry.write_text('.global _start\n.extern fn_main\n_start:li r7,#2000000\ncall fn_main\nhalt\n')
        startup=self.path/'entry.o';self.run_tool([ASM,'-r',entry,'-o',startup])
        for base in [1000000,MAX-100]:
            image=self.path/'image.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',str(base),startup,*objects,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-s','30000000','-d',image])
            self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
    def test_wide_literals_storage_unicode_and_native_extents(self):
        self.execute(r'''#include <stddef.h>
wchar_t text[5]=L"A\u03bb\U0001f600";
const wchar_t *p=L"wide" L"42";
int main(void){wchar_t local[3]=L"\x10000x";
 if(sizeof(wchar_t)!=1 || sizeof(text)!=5 || text[1]!=955 || text[2]!=128512)return -1;
 if(text[3] || text[4] || local[0]!=65536 || local[1]!=120 || local[2])return -2;
 if(L'\U0001f600'!=128512 || L'\x377dffffffff'==0)return -3;
 if(p[4]!=52 || p[5]!=50 || p[6])return -4;
 char c=9842;wchar_t large=1000000;if(c!=-9841 || large!=1000000)return -5;
 return 42;}
'''.replace("L'\\x377dffffffff'==0",f"L'\\x{MAX:x}'!={MAX}"))
    def test_raw_utf8_source_decodes_to_wide_unicode_scalars(self):
        self.execute('''#include <stddef.h>
const wchar_t *text=L"λ😀";int main(void){if(text[0]!=955 || text[1]!=128512 || text[2])return -1;return 42;}
''')
    def test_utf16_roundtrips_against_python_unicode_oracle(self):
        generator=random.Random(1627)
        points=[0,65,0xd7ff,0xe000,0xffff,0x10000,0x1f600,0x10ffff]
        while len(points)<56:
            point=generator.randrange(0x110000)
            if not 0xd800<=point<=0xdfff:points.append(point)
        units=[chr(p).encode('utf-16-le') for p in points]
        first=[int.from_bytes(u[:2],'little') for u in units];second=[int.from_bytes(u[2:],'little') if len(u)>2 else 0 for u in units]
        text='#include <k3/utf16.h>\n'
        for name,values in [('scalar',points),('first',first),('second',second),('count',[len(u)//2 for u in units])]:
            text+=f'int {name}[{len(points)}]={{'+','.join(map(str,values))+'};\n'
        text+=f'''int main(void){{int i=0;while(i<{len(points)}){{unsigned pair[2]={{999,999}};wchar_t value=-9;
 if(k3t_utf16_encode(scalar[i],pair,2)!=count[i] || pair[0]!=(unsigned)first[i])return -1;
 if(count[i]==2 && pair[1]!=(unsigned)second[i])return -2;
 if(k3t_utf16_decode(pair,count[i],&value)!=count[i] || value!=scalar[i])return -3;
 unsigned octets[2];unsigned recovered=0;
 if(!k3t_utf16_store(pair[0],0,octets) || !k3t_utf16_load(octets,0,&recovered) || recovered!=pair[0])return -4;
 if(!k3t_utf16_store(pair[0],1,octets) || !k3t_utf16_load(octets,1,&recovered) || recovered!=pair[0])return -5;
 i++;}}return 42;}}'''
        self.execute(text,True)
    def test_invalid_utf16_and_octets_preserve_outputs(self):
        self.execute('''#include <k3/utf16.h>
int main(void){unsigned pair[2]={55296,65};wchar_t value=42;
 if(k3t_utf16_decode(pair,2,&value) || value!=42)return -1;
 if(k3t_utf16_decode(pair,1,&value) || value!=42)return -2;
 pair[0]=56320;if(k3t_utf16_decode(pair,2,&value) || value!=42)return -3;
 pair[0]=65536;if(k3t_utf16_decode(pair,2,&value) || value!=42)return -4;
 pair[0]=7;pair[1]=9;
 if(k3t_utf16_encode(128512,pair,1) || pair[0]!=7 || pair[1]!=9)return -5;
 if(k3t_utf16_encode(55296,pair,2) || pair[0]!=7)return -6;
 if(k3t_utf16_encode(-1,pair,2) || k3t_utf16_encode(1114112,pair,2))return -7;
 unsigned octets[2]={256,0};unsigned result=42;
 if(k3t_utf16_load(octets,0,&result) || result!=42)return -8;
 if(k3t_utf16_store(65536,0,pair) || pair[0]!=7 || pair[1]!=9)return -9;
 return 42;}
''',True)
    def test_invalid_literals_and_binary_wchar_flags_reject(self):
        cases=[r"int main(){return L'\U00110000';}",r"int main(){return L'\ud800';}",
               'int main(){int *p=L"x" "y";return 0;}',r"int main(){return L'\u123';}",
               f'int main(){{return L\'\\x{MAX+1:x}\';}}']
        for raw in [b'\xc0\x80',b'\xed\xa0\x80',b'\xf4\x90\x80\x80',b'\xe2\x82']:
            cases.append(b'int main(){int *p=L"'+raw+b'";return 0;}')
        for text in cases:
            source=self.path/'bad.c';out=self.path/'protected.s';source.write_bytes(text if isinstance(text,bytes) else text.encode());out.write_text('preserved')
            self.run_tool([CC,source,'-o',out],False);self.assertEqual(out.read_text(),'preserved')
if __name__=='__main__':unittest.main(verbosity=2)
