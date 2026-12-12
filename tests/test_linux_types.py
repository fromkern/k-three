#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native architecture types and checked binary interoperability, executed on K3."""
from pathlib import Path
import json
import os
import random
import subprocess
import sys
import tempfile
import unittest
from test_math54 import WideGuest
ROOT=Path(__file__).resolve().parents[1]
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
DRIVER=ROOT/'tools/k3-linux-cc'
INCLUDES=['-I'+str(ROOT/'linux/native/include'),'-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/arch/k3/include/uapi')]
class HexBoundary(WideGuest):
    header='k3_hex'
    sources=[]
    def test_invalid_native_octets_trap(self):
        for value in (256,19682,7625597484986):
            self.execute('int main(void){return k3_hex_octet('+str(value)+'UL);}',False)

class LinuxTypes(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory(prefix='k3-linux-types-');self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def run_tool(self,args,good=True,**kwargs):
        result=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=90,**kwargs)
        self.assertEqual(result.returncode==0,good,(args,result.stdout,result.stderr));return result
    def execute(self,sources,flags=()):
        objects=[]
        for i,text in enumerate(sources):
            source=self.path/f'unit{i}.c';obj=self.path/f'unit{i}.o';source.write_text(text)
            self.run_tool([sys.executable,DRIVER,'-c',*INCLUDES,*flags,source,'-o',obj]);objects.append(obj)
        source=self.path/'start.s';obj=self.path/'start.o'
        source.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',source,'-o',obj]);objects.insert(0,obj)
        for base in [1000000,(3**27-1)//2+1000]:
            image=self.path/'image.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,*objects,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-s','50000000','-d',image])
            self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
        return objects[1:]
    def test_wcslen_remains_an_external_native_call(self):
        caller='''#include <stddef.h>
size_t wcslen(const wchar_t *p);
int main(void){const wchar_t *text=L"A\\U0001f642Z";if(sizeof(wchar_t)!=1 || text[1]!=128578)return -1;return 39+wcslen(text);}
'''
        implementation='''#include <stddef.h>
size_t wcslen(const wchar_t *p){size_t n=0;while(p[n])n++;return n;}
'''
        objects=self.execute([caller,implementation],['-fno-builtin-wcslen'])
        data=json.loads(objects[0].read_text())
        self.assertTrue(any(r['symbol']=='fn_wcslen' for r in data['relocations']))
        before=objects[0].read_bytes()
        self.run_tool([sys.executable,DRIVER,'-c',*INCLUDES,self.path/'unit0.c','-o',objects[0]])
        self.assertEqual(before,objects[0].read_bytes())
    def test_native_and_binary_layout_and_checked_codec_oracle(self):
        rng=random.Random(270064)
        cases=[(w,v) for w in (1,2,4,8) for v in (0,1,2**(8*w)-1,2**(8*w-1))]
        cases += [(w,rng.randrange(2**(8*w))) for w in (1,2,4,8) for _ in range(12)]
        code='''#include <k3/binary.h>
int main(void){
if(sizeof(__k3_s9)!=1 || sizeof(__k3_u9)!=1 || sizeof(__k3_s27)!=1 || sizeof(__k3_u27)!=1 || sizeof(void *)!=1)return -1;
if(sizeof(__u8)!=1 || sizeof(__u16)!=2 || sizeof(__u32)!=4 || sizeof(__u64)!=8 || sizeof(__s64)!=8)return -2;
__k3_s27 signed_word=-3812798742493;__k3_u27 natural=7625597484986U;
if(signed_word!=-3812798742493 || natural<=3812798742493U)return -3;
int limbs[2];unsigned char octets[8];int endian=0;
'''
        arrays={'widths':[w for w,v in cases],'low':[v%(2**32) for w,v in cases],
                'high':[v//(2**32) for w,v in cases],
                'expected':[byte for w,v in cases for endian in ('little','big')
                            for byte in list(v.to_bytes(w,endian))+[0]*(8-w)]}
        declarations=''
        for name,values in arrays.items():
            declarations+=f'int {name}[{len(values)}]={{'+','.join(map(str,values))+'};\n'
        code=declarations+code
        code+=f'int n=0;while(n<{len(cases)}){{endian=0;while(endian<2){{int w=widths[n];'
        code+='if(!k3t_binary_encode(low[n],high[n],w,endian,octets))return -4;'
        code+='int i=0;while(i<w){if(octets[i]!=expected[n*16+endian*8+i])return -5;i++;}'
        code+='if(!k3t_binary_decode(octets,w,endian,limbs) || limbs[0]!=low[n] || limbs[1]!=high[n])return -6;endian++;}n++;}'
        code+='return 42;}\n'
        self.execute([code,(ROOT/'linux/native/lib/binary.c').read_text()])
    def test_invalid_boundaries_preserve_outputs(self):
        self.execute(['''#include <k3/binary.h>
int main(void){unsigned char data[8]={1,2,3,256,5,6,7,8};int out[2]={41,42};
if(k3t_binary_decode(data,8,0,out) || out[0]!=41 || out[1]!=42)return -1;
if(k3t_binary_decode(data,3,0,out) || k3t_binary_decode(data,1,2,out) || k3t_binary_decode(0,1,0,out) || k3t_binary_decode(data,1,0,0))return -2;
if(k3t_binary_encode(-1,0,8,0,data) || k3t_binary_encode(0,4294967296,8,0,data) || k3t_binary_encode(256,0,1,0,data) || k3t_binary_encode(0,1,4,0,data) || k3t_binary_encode(0,0,3,0,data) || k3t_binary_encode(0,0,1,2,data) || k3t_binary_encode(0,0,1,0,0))return -3;
if(data[0]!=1 || data[3]!=256 || out[0]!=41 || out[1]!=42)return -4;return 42;}
''',(ROOT/'linux/native/lib/binary.c').read_text()])
    def test_native_short_against_independent_radix_oracle(self):
        rng=random.Random(180027);radix=3**18;limit=(radix-1)//2
        values=[-(3**27-1)//2,-radix,-limit-1,-limit,-1,0,1,limit,limit+1,radix,(3**27-1)//2]
        values += [rng.randrange(-(3**27-1)//2,(3**27-1)//2+1) for _ in range(24)]
        signed=[(v+limit)%radix-limit for v in values];natural=[v%radix for v in values]
        source='#include <asm/types.h>\n'
        for typename,name,items in [('int','values',values),('int','signed_values',signed),('int','natural_values',natural),
                                    ('short','static_signed',values),('unsigned short','static_unsigned',values)]:
            source+=typename+' '+name+'['+str(len(items))+']={'+','.join(map(str,items))+'};\n'
        source+='short narrow(short value){return value;} unsigned short unarrow(unsigned short value){return value;}\n'
        source+='int main(void){int i=0;if(sizeof(short)!=1 || sizeof(__k3_s18)!=1 || sizeof(__k3_u18)!=1)return -1;'
        source+=f'while(i<{len(values)}){{short s=values[i];unsigned short u=values[i];'
        source+='if(s!=signed_values[i] || u!=natural_values[i] || static_signed[i]!=s || static_unsigned[i]!=u)return -2;'
        source+='if(narrow(values[i])!=s || unarrow(values[i])!=u || (short)values[i]!=s || (unsigned short)values[i]!=u)return -3;i++;}'
        source+=f'short edge={limit};if(edge++!={limit} || edge!={-limit})return -4;'
        source+=f'unsigned short top={radix-1};top++;if(top!=0 || (unsigned short)-1!={radix-1})return -5;'
        source+='short promoted=-1;unsigned short positive=1;if(promoted+positive!=0)return -6;return 42;}'
        self.execute([source])
    def test_hex_byte_formats(self):
        tables='const char hex_asc[17]="0123456789abcdef";const char hex_asc_upper[17]="0123456789ABCDEF";'
        source="""#include <asm/k3_hex.h>
#include <asm/types.h>
int main(void){
 char buf[5];u8 wire;int i=0;
 buf[4]='!';
 while(i<256){
  wire.octets[0]=i;
  if(hex_byte_pack(buf,wire.octets[0])!=buf+2)return -1;
  if(hex_byte_pack_upper(buf+2,wire.octets[0])!=buf+4 || buf[4]!='!')return -2;
  int hi=i/16;int lo=i%16;
  if(buf[0]!=(hi<10?'0'+hi:'a'+hi-10) || buf[1]!=(lo<10?'0'+lo:'a'+lo-10))return -3;
  if(buf[2]!=(hi<10?'0'+hi:'A'+hi-10) || buf[3]!=(lo<10?'0'+lo:'A'+lo-10))return -4;
  i++;
 }
 return 42;
}"""
        self.execute([source,tables])

    def test_gnu_void_offsets_use_native_cells(self):
        source="""int main(void){
 void *p=(void *)3812798742493;const void *base=p;
 if((int)++p!=-3812798742493 || p-base!=1)return -1;
 if(p-1!=base || 2+base!=p+1)return -2;
 return 42;
}"""
        self.execute([source],['-std=gnu11'])
        self.execute([source],['-std=gnu17'])
        for standard in ['c11','c17']:
            self.run_tool([sys.executable,DRIVER,'-S','-std='+standard,'-xc','-','-o',self.path/'bad.s'],
                          False,input=source)
    def test_ordered_native_publication(self):
        source="""#include <asm/barrier.h>
struct item {struct item *next;int data;};
int main(void){
 struct item a;struct item b;
 struct item *slots[2];int i=0;int j=0;int v=41;
 void *opaque=&a;
 __typeof__(*(opaque=0)) *identity=opaque;
 if(identity!=&a || opaque!=&a)return -3;
 smp_store_release(&slots[i++],&a);
 smp_store_release(&a.next,&b);
 smp_store_release(&b.data,++v);
 const struct item *p=smp_load_acquire(&slots[j++]);
 if(i!=1 || j!=1 || v!=42 || p!=&a)return -1;
 struct item *q=smp_load_acquire(&p->next);
 if(q!=&b)return -2;
 smp_acquire__after_ctrl_dep();
 return smp_load_acquire(&q->data);
}"""
        self.execute([source])
        for stmt in ('smp_store_release(p,*p);','smp_load_acquire(p);'):
            self.run_tool([sys.executable,DRIVER,'-S',*INCLUDES,'-xc','-','-o',self.path/'bad.s'],False,
                          input='#include <asm/barrier.h>\nstruct W{int a,b;};void f(struct W *p){'+stmt+'}')
    def test_native_once_and_posix_layouts(self):
        self.execute(['''#include <asm/posix_types.h>
#include <asm/rwonce.h>
int main(void){int value=41;int *p=&value;
if(sizeof(__kernel_size_t)!=1 || sizeof(__kernel_loff_t)!=2 || sizeof(__kernel_uid16_t)!=2)return -1;
if(READ_ONCE(*p)!=41 || WRITE_ONCE(*p,42)!=42 || READ_ONCE_NOCHECK(value)!=42)return -2;
if(read_word_at_a_time(p)!=42U)return -3;__k3_s54 wide;wide.low=-3812798742493;wide.high=-3812798742493;
if(sizeof(wide)!=2 || wide.low!=-3812798742493 || wide.high!=-3812798742493)return -4;return 42;}
'''])
        obj=self.path/'wide.o';obj.write_bytes(b'preserved')
        self.run_tool([sys.executable,DRIVER,'-c',*INCLUDES,'-xc','-','-o',obj],False,
                      input='#include <asm/rwonce.h>\nint f(void){int array[2];return READ_ONCE(array);}')
        self.assertEqual(obj.read_bytes(),b'preserved')
    def test_word_layout_attributes_and_aggregate_capacity(self):
        definitions=''.join('struct T'+str(i)+'{short value;__u64 wire;} __attribute__((packed,aligned(1)));' for i in range(40))
        self.execute(['#include <asm/types.h>\n'+definitions+'''int main(void){struct T39 value;value.value=193710245;value.wire.octets[7]=255;
if(sizeof(value)!=9 || __builtin_offsetof(struct T39,wire)!=1 || value.value!=-193710244 || value.wire.octets[7]!=255)return -1;return 42;}
'''])
        for attribute in ['aligned(3)','aligned(2)','unused']:
            obj=self.path/'attribute.o';obj.write_bytes(b'preserved')
            self.run_tool([sys.executable,DRIVER,'-c',*INCLUDES,'-xc','-','-o',obj],False,
                input='struct S{int word;} __attribute__(('+attribute+'));int f(void){return sizeof(struct S);}')
            self.assertEqual(obj.read_bytes(),b'preserved')
    def test_binary_fields_reject_implicit_scalar_arithmetic(self):
        obj=self.path/'bad.o';obj.write_bytes(b'preserved')
        self.run_tool([sys.executable,DRIVER,'-c',*INCLUDES,'-xc','-','-o',obj],False,
                      input='#include <asm/types.h>\nint f(void){__u64 external;return external+1;}')
        self.assertEqual(obj.read_bytes(),b'preserved')
        self.run_tool([sys.executable,DRIVER,'-c',*INCLUDES,'-xc','-','-o',obj],False,
                      input='short unsigned signed invalid;')
        self.assertEqual(obj.read_bytes(),b'preserved')
        result=self.run_tool([sys.executable,DRIVER,'-E','-P',*INCLUDES,'-D__ASSEMBLY__','-xc','-'],input='#include <asm/types.h>\n')
        self.assertNotIn('typedef',result.stdout)
if __name__=='__main__':unittest.main(verbosity=2)
