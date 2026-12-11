#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Execute native perf wire codecs and allocation metadata against Python oracles."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
R=3**27;M=(R-1)//2;MULTIPLIER=2912719054739
class PerfWire(unittest.TestCase):
    def run_tool(self,cmd,good=True):
        r=subprocess.run(list(map(str,cmd)),text=True,capture_output=True,timeout=180)
        self.assertEqual(r.returncode==0,good,(cmd,r.stdout,r.stderr));return r
    def execute(self,text,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-perf-wire-') as directory:
            work=Path(directory);unit=work/'probe.c';unit.write_text(text)
            objects=[];units=[unit]+[ROOT/'linux/arch/k3/lib'/n for n in ['wire_bits.c','alloc_math.c','find_native.c','bitops.c']]+[ROOT/'linux/native/lib'/n for n in ['control.c','atomic.c']]
            for i,source in enumerate(units):
                obj=work/f'unit{i}.o';self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),source,'-o',obj]);objects.append(obj)
            entry=work/'entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
            start=work/'start.o';self.run_tool([ASM,'-r',entry,'-o',start])
            for address in [1000000,M+1000]:
                image=work/'image.k3b';self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',address,start,*objects,'-o',image])
                r=self.run_tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',r.stdout);self.assertIn('r7 = 2000000\n',r.stdout)
                else:self.assertEqual(r.returncode,2);self.assertIn('reason=explicit',r.stdout)
    def test_cross_octet_fields_and_preserved_neighbors(self):
        rng=random.Random(640027);rows=[]
        for cells in [2,4,8]:
            for width in [1,2,7,8,9,16,26,31,32]:
                for first in [0,1,7,8,15,31,32,63]:
                    if first+width<=cells*8:rows.append((cells,first,width))
        self.assertEqual(len(rows),121)
        arrays={n:[] for n in ['cells','first','width','initial','expected','old','value']}
        for cells,first,width in rows:
            initial=[rng.randrange(256) for _ in range(8)];number=sum(initial[i]*256**i for i in range(cells));mask=(1<<width)-1
            value=rng.randrange(1<<width);changed=(number&~(mask<<first))|(value<<first)
            expected=[(changed//256**i)%256 if i<cells else initial[i] for i in range(8)]
            for n,v in [('cells',[cells]),('first',[first]),('width',[width]),('initial',initial),('expected',expected),('old',[(number>>first)&mask]),('value',[value])]:arrays[n]+=v
        code='#include <asm/k3_wire.h>\n'
        for name,values in arrays.items():code+='unsigned long '+name+'['+str(len(values))+']={'+','.join(str(v)+'UL' for v in values)+'};\n'
        code+='unsigned char wire[8];int main(void){int i=0;'
        code+=f'while(i<{len(rows)})' +'''{int j=0;while(j<8){wire[j]=initial[i*8+j];j++;}
unsigned long value_out=999;int any=99;
if(!k3_wire_get(wire,cells[i],first[i],width[i],&value_out) || value_out!=old[i])return -1;
if(!k3_wire_put(wire,cells[i],first[i],width[i],value[i]) || !k3_wire_get(wire,cells[i],first[i],width[i],&value_out) || value_out!=value[i])return -2;
if(!k3_wire_any(wire,cells[i],first[i],width[i],&any) || any!=(value[i]!=0))return -3;
j=0;while(j<8){if(wire[j]!=expected[i*8+j])return -4;j++;}i++;}return 42;}
''';self.execute(code)
    def test_full_width_any_and_binary64_context_records(self):
        code='#include <asm/k3_wire.h>\n#include <asm/k3_perf.h>\nunsigned char wire[8];int main(void){int i=0,found=9;'
        for bit in range(64):
            code+='i=0;while(i<8){wire[i]=0;i++;}'+f'wire[{bit//8}]={2**(bit%8)};'
            code+='if(!k3_wire_any(wire,8,0,64,&found) || found!=1)return -1;'
            code+=f'if(!k3_wire_any(wire,8,{bit},1,&found) || found!=1)return -2;'
        for identifier in [32,128,512,2048,2176,2560,4095]:
            val=(-identifier)%(1<<64);expected=[(val//256**i)%256 for i in range(8)]
            code+=f'if(!k3_perf_context_encode(wire,{identifier}))return -3;'
            for i,byte in enumerate(expected):code+=f'if(wire[{i}]!={byte})return -4;'
            code+=f'unsigned int out{identifier}=0;if(!k3_perf_context_decode(wire,&out{identifier}) || out{identifier}!={identifier})return -5;'
        code+='return 42;}';self.execute(code)
    def test_invalid_records_leave_destinations_unchanged(self):
        self.execute('''#include <asm/k3_wire.h>
#include <asm/k3_perf.h>
unsigned char wire[8];int main(void){int i=0;while(i<8){wire[i]=255;i++;}
unsigned long out=123;int any=123;unsigned int context=123;
if(k3_wire_get(wire,8,0,33,&out) || out!=123 || k3_wire_put(wire,8,63,2,1))return -1;
if(k3_wire_put(wire,8,0,1,2) || wire[0]!=255)return -2;
if(k3_wire_get(wire,3,0,1,&out) || k3_wire_get(wire,8,-1,1,&out) || k3_wire_any(wire,8,0,0,&any) || any!=123)return -3;
wire[7]=256;if(k3_wire_get(wire,8,0,1,&out) || out!=123 || k3_wire_put(wire,8,0,1,0) || wire[0]!=255 || k3_wire_any(wire,8,0,64,&any))return -4;
if(k3_perf_context_decode(wire,&context) || context!=123 || k3_perf_context_encode(wire,123) || wire[7]!=256)return -5;
return 42;}
''')
    def test_ternary_hash_matches_independent_modular_oracle(self):
        rng=random.Random(270018);values=[0,1,2,M,M+1,R-1]+[rng.randrange(R) for _ in range(24)]
        code='#include <asm/k3_hash.h>\nint main(void){unsigned long value=0;'
        for value in values:
            mixed=value*MULTIPLIER%R;code+=f'value={value}UL;if(k3_hash_word(value)!={mixed}UL)return -1;'
            for width in [0,1,8,26,27]:code+=f'if(hash_long(value,{width})!={mixed//3**(27-width)}UL || hash_ptr((void *)value,{width})!={mixed//3**(27-width)}UL)return -2;'
        code+='return 42;}';self.execute(code)
    def test_native_bitmap_scans_against_boolean_oracle(self):
        rng=random.Random(270018);maps=[[rng.randrange(2) for _ in range(81)] for _ in range(3)]
        code='#include <asm/k3_find.h>\n'
        for name,bits in zip('abc',maps):
            words=[sum(bits[j+i]*3**i for i in range(27)) for j in range(0,81,27)]
            code+='unsigned long '+name+'[3]={'+','.join(str(w)+'UL' for w in words)+'};\n'
        code+='int main(void){'
        for size in [0,1,26,27,28,53,54,55,80,81]:
            for start in [0,1,26,27,53,54,80,81,90]:
                for name,predicate in [('find_next_and_bit',lambda i:maps[0][i] and maps[1][i]),('find_next_andnot_bit',lambda i:maps[0][i] and not maps[1][i]),('find_next_or_bit',lambda i:maps[0][i] or maps[1][i])]:
                    expected=next((i for i in range(start,size) if predicate(i)),size)
                    code+=f'if({name}(a,b,{size},{start})!={expected})return -1;'
            for name,args,predicate in [('find_first_and_bit','a,b',lambda i:maps[0][i] and maps[1][i]),('find_first_andnot_bit','a,b',lambda i:maps[0][i] and not maps[1][i]),('find_first_and_and_bit','a,b,c',lambda i:maps[0][i] and maps[1][i] and maps[2][i])]:
                expected=next((i for i in range(size) if predicate(i)),size);code+=f'if({name}({args},{size})!={expected})return -2;'
            for name,args,predicate in [('find_nth_bit','a',lambda i:maps[0][i]),('find_nth_and_bit','a,b',lambda i:maps[0][i] and maps[1][i]),('find_nth_and_andnot_bit','a,b,c',lambda i:maps[0][i] and maps[1][i] and not maps[2][i])]:
                found=[i for i in range(size) if predicate(i)]
                for nth in [0,1,2,15,80]:
                    expected=found[nth] if nth<len(found) else size;code+=f'if({name}({args},{size},{nth})!={expected})return -3;'
            expected=next((i for i in reversed(range(size)) if maps[0][i]),size);code+=f'if(find_last_bit(a,{size})!={expected})return -4;'
        # Distinct octet representation checks explicit external LE scan paths.
        wire=[rng.randrange(256) for _ in range(8)]
        code+='unsigned char wire[8]={' + ','.join(map(str,wire))+'};'
        for size in [0,1,7,8,9,31,63,64]:
            for start in [0,1,7,8,31,63,64,70]:
                for name,want in [('find_next_bit_le',1),('find_next_zero_bit_le',0)]:
                    expected=next((i for i in range(start,size) if (wire[i//8]//2**(i%8))%2==want),size)
                    code+=f'if({name}(wire,{size},{start})!={expected})return -5;'
            expected=next((i for i in range(size) if (wire[i//8]//2**(i%8))%2==0),size)
            code+=f'if(find_first_zero_bit_le(wire,{size})!={expected})return -6;'
        code+='return 42;}';self.execute(code)
        self.execute('#include <asm/k3_find.h>\nunsigned char bad[1]={256};int main(void){find_next_bit_le(bad,1,0);return 42;}',False)
        self.execute('#include <asm/k3_find.h>\nunsigned long bad[1]={2};int main(void){find_last_bit(bad,1);return 42;}',False)

    def test_native_zone_policy_and_metadata_preservation(self):
        code='#include <asm/k3_alloc.h>\nunsigned long flags;int main(void){'
        for combination in range(16):
            dma=combination%2;high=(combination//2)%2;dma32=(combination//4)%2;movable=(combination//8)%2
            if dma+high+dma32>1:continue
            word=sum(((combination//2**i)%2)*3**i for i in range(4))
            code+=f'if(k3_gfp_zone({word}UL)!={int(high and movable)})return -1;'
        for a in [0,1]:
            for b in [0,1]:
                code+=f'if(k3_gfp_migrate({a*27+b*81}UL,0)!={a+2*b} || k3_gfp_migrate({a*27+b*81}UL,1)!=0)return -2;'
        # Use known 0/1-trit flags, not arbitrary binary integer patterns.
        code+='flags=1UL+3UL+81UL;k3_page_zone_set(&flags,1,26);if(k3_page_zone_get(flags,26)!=1 || flags!=2541865828414UL)return -3;k3_page_zone_set(&flags,0,26);if(flags!=85UL)return -4;return 42;}'
        self.execute(code)
        self.execute('#include <asm/k3_alloc.h>\nint main(void){k3_gfp_zone(1UL+3UL);return 42;}',False)
        self.execute('#include <asm/k3_hash.h>\nint main(void){hash_long(1,28);return 42;}',False)
if __name__=='__main__':unittest.main(verbosity=2)
