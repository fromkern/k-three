#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native Linux bitmap operations against independent boolean-list oracles."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
def words(bits):return [sum(v*3**i for i,v in enumerate(bits[j:j+27])) for j in range(0,len(bits),27)]
def declaration(name,bits):
    values=words(bits);return 'unsigned long '+name+'['+str(len(values))+']={'+','.join(str(v)+'UL' for v in values)+'};\n'
class NativeBitmaps(unittest.TestCase):
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,body,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-linux-bitmap-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text('#include <asm/k3_bitmap.h>\n'+body)
            objects=[]
            units=[source]+[ROOT/'linux/arch/k3/lib'/n for n in ['bitmap_native.c','find_native.c','bitops.c']]+[ROOT/'linux/native/lib'/n for n in ['control.c','atomic.c']]
            for i,unit in enumerate(units):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'start.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n');start=work/'start.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
    def check(self,name,bits,code=-1):
        return ''.join(f'if({name}[{i}]!={value}UL)return {code};' for i,value in enumerate(words(bits)))
    def test_logic_queries_tails_and_aliases(self):
        rng=random.Random(270019);bits=[[rng.randrange(2) for _ in range(81)] for _ in range(3)]
        # Unused cells include digit 2, even in the highest trit: queries must
        # ignore them, while real active digit 2 is rejected in another test.
        code=''.join(declaration(n,v) for n,v in zip('abc',bits))+'unsigned long out[4],alias[3];int main(void){'
        for n in [0,1,26,27,28,53,54,55,80,81]:
            a,b,c=[v[:n] for v in bits];padded=lambda v:v+[0]*((-len(v))%27)
            for func,result in [('and',[x and y for x,y in zip(a,b)]),('or',[x or y for x,y in zip(a,b)]),('xor',[x!=y for x,y in zip(a,b)]),('andnot',[x and not y for x,y in zip(a,b)])]:
                code+='out[0]=123;out[1]=123;out[2]=123;out[3]=321;'
                code+=(f'if(bitmap_{func}(out,a,b,{n})!={int(any(result))})return -7;' if func in ['and','andnot'] else f'bitmap_{func}(out,a,b,{n});')+self.check('out',padded(result))
                if n==0:code+='if(out[0]!=123)return -2;'
                code+='if(out[3]!=321)return -3;'
                code+=f'bitmap_copy(alias,a,81);bitmap_{func}(alias,alias,b,{n});'+self.check('alias',padded(result))
            code+=f'bitmap_complement(out,a,{n});'+self.check('out',padded([not x for x in a]))
            code+=f'bitmap_replace(out,a,b,c,{n});'+self.check('out',padded([y if z else x for x,y,z in zip(a,b,c)]))
            conditions=[('equal','a,b',a==b),('subset','a,b',all(not x or y for x,y in zip(a,b))),('intersects','a,b',any(x and y for x,y in zip(a,b))),('or_equal','a,b,c',all((x or y)==z for x,y,z in zip(a,b,c))),('empty','a',not any(a)),('full','a',all(a)),('weight','a',sum(a)),('weight_and','a,b',sum(x and y for x,y in zip(a,b))),('weight_andnot','a,b',sum(x and not y for x,y in zip(a,b)))]
            for func,args,expected in conditions:code+=f'if(bitmap_{func}({args},{n})!={int(expected)})return -4;'
        code+='a[0]=5083731656659UL;b[0]=1UL;if(!bitmap_equal(a,b,1) || bitmap_weight(a,1)!=1 || !bitmap_full(a,1))return -5;bitmap_complement(out,a,1);if(out[0]!=0)return -6;return 42;}'
        self.execute(code)
    def test_storage_masks_extension_and_single_evaluation(self):
        code='''unsigned long a[5],b[5];int calls;
_Static_assert(__builtin_types_compatible_p(__typeof__(__bitmap_weight_and(a,b,0)),unsigned int),"upstream internal weight return type");
_Static_assert(__builtin_types_compatible_p(__typeof__(__bitmap_weight_andnot(a,b,0)),unsigned int),"upstream internal andnot weight return type");
unsigned long constant_masks[3]={BITMAP_LAST_WORD_MASK(27),BITMAP_LAST_WORD_MASK(28),BITMAP_FIRST_WORD_MASK(26)};
_Static_assert(bitmap_size(7625597484986UL)==282429536481UL,"full native bitmap extent");
unsigned long size(void){calls++;return 28;}
int main(void){
if(constant_masks[0]!=3812798742493UL || constant_masks[1]!=1UL || constant_masks[2]!=2541865828329UL)return -10;
if(bitmap_size(0)!=0 || bitmap_size(27)!=1 || bitmap_size(28)!=2 || bitmap_size(7625597484986UL)!=282429536481UL)return -1;
if(bitmap_size(size())!=2 || calls!=1)return -2;
if(BITMAP_FIRST_WORD_MASK(0)!=3812798742493UL || BITMAP_FIRST_WORD_MASK(26)!=2541865828329UL || BITMAP_LAST_WORD_MASK(27)!=3812798742493UL || BITMAP_LAST_WORD_MASK(28)!=1UL)return -3;
a[0]=7;a[1]=8;a[2]=9;bitmap_zero(a,0);if(a[0]!=7)return -4;bitmap_fill(a,28);
if(a[0]!=3812798742493UL || a[1]!=3812798742493UL || a[2]!=9)return -5;
bitmap_copy_clear_tail(b,a,28);if(b[0]!=3812798742493UL || b[1]!=1UL)return -6;
if(__bitmap_weight_and(b,b,28)!=28 || __bitmap_weight_andnot(b,b,28)!=0)return -11;
bitmap_copy_and_extend(b,b,28,81);if(b[0]!=3812798742493UL || b[1]!=1UL || b[2]!=0)return -7;
bitmap_zero(a,81);bitmap_set(a,25,5);if(a[0]!=3389154437772UL || a[1]!=13UL)return -8;
bitmap_clear(a,26,2);if(a[0]!=847288609443UL || a[1]!=12UL)return -9;
bitmap_zero((unsigned long *)0,0);return 42;}
''';self.execute(code)
        self.execute('int main(void){'+''.join(f'if(k3_flags_words({n}UL)!={(n+26)//27}UL)return -1;' for n in [M-1,M,M+1,R-28,R-27,R-2,R-1])+'return 42;}')
    def test_shifts_cuts_and_packed_reads(self):
        rng=random.Random(270020);bits=[rng.randrange(2) for _ in range(81)]
        code=declaration('a',bits)+'unsigned long out[3],alias[3];int main(void){'
        for n in [1,26,27,28,55,81]:
            for shift in [0,1,26,27,28,81]:
                for func,result in [('left',([0]*shift+bits[:n])[:n]),('right',(bits[:n][shift:]+[0]*n)[:n])]:
                    code+=f'bitmap_shift_{func}(out,a,{shift},{n});'+self.check('out',result)
                    code+=f'bitmap_copy(alias,a,81);bitmap_shift_{func}(alias,alias,{shift},{n});'+self.check('alias',result)
        for first,cut,n in [(0,0,81),(0,1,81),(25,5,55),(26,28,81),(27,54,81),(81,0,81),(90,0,81),(25,90,81)]:
            result=(bits[:min(first,n)]+bits[min(first+cut,n):n]+[0]*min(cut,max(0,n-first)))[:n]
            code+=f'bitmap_cut(out,a,{first},{cut},{n});'+self.check('out',result)
            code+=f'bitmap_copy(alias,a,81);bitmap_cut(alias,alias,{first},{cut},{n});'+self.check('alias',result)
        # Upstream bitmap_cut explicitly allows partial word overlaps.
        code+='unsigned long overlap[5];'
        for offset in [0,1]:
            for first,cut in [(0,0),(0,1),(25,5),(26,40)]:
                result=(bits[:first]+bits[first+cut:81]+[0]*cut)[:81]
                code+=f'bitmap_copy(overlap+{offset},a,81);bitmap_cut(overlap+{1-offset},overlap+{offset},{first},{cut},81);'
                code+=''.join(f'if(overlap[{1-offset+i}]!={value}UL)return -8;' for i,value in enumerate(words(result)))
        for start,width in [(0,27),(25,8),(26,27),(27,1),(53,27)]:
            expected=sum(bits[start+i]*3**i for i in range(width));code+=f'if(bitmap_read(a,{start},{width})!={expected}UL)return -2;'
            value=sum((i%2)*3**i for i in range(width));result=bits[:];result[start:start+width]=[i%2 for i in range(width)]
            code+=f'bitmap_copy(alias,a,81);bitmap_write(alias,{value}UL,{start},{width});'+self.check('alias',result)
        for value in [0,1,128,255,256,R-1]:
            result=bits[:];result[25:33]=[(value//2**i)%2 for i in range(8)]
            code+=f'bitmap_copy(alias,a,81);bitmap_set_value8(alias,{value}UL,25);'+self.check('alias',result)+f'if(bitmap_get_value8(alias,25)!={value%256})return -3;'
        code+='bitmap_copy(alias,a,81);bitmap_write(alias,2,0,0);bitmap_write(alias,2,0,28);if(!bitmap_equal(alias,a,81) || bitmap_read(a,0,28)!=0)return -4;return 42;}'
        self.execute(code)
    def test_mapping_and_zero_area_numeric_alignment(self):
        a=[int(i in [0,1,5,26,27,28,53]) for i in range(54)];old=[int(i in [1,5,26,28]) for i in range(54)];new=[int(i in [3,27,51]) for i in range(54)]
        code=declaration('a',a)+declaration('old',old)+declaration('value',new)+'unsigned long out[2],area[3];int main(void){'
        scattered=[0]*54;gathered=[0]*54;k=0
        for i,x in enumerate(old):
            if x:scattered[i]=a[k];gathered[k]=a[i];k+=1
        code+='bitmap_scatter(out,a,old,54);'+self.check('out',scattered)+'bitmap_gather(out,a,old,54);'+self.check('out',gathered)
        domain=[i for i,x in enumerate(old) if x];target=[i for i,x in enumerate(new) if x];result=[0]*54
        for i,x in enumerate(a):
            dest=target[domain.index(i)%len(target)] if i in domain else i
            if x:result[dest]=1
        code+='bitmap_remap(out,a,old,value,54);'+self.check('out',result)
        onto=[0]*54;k=0
        for i,x in enumerate(old):
            if x:onto[i]=a[k];k+=1
        code+='bitmap_onto(out,a,old,54);'+self.check('out',onto)
        folded=[0]*54
        for i,x in enumerate(a):
            if x:folded[i%7]=1
        code+='bitmap_fold(out,a,7,54);'+self.check('out',folded)+'bitmap_fold(out,a,81,54);'+self.check('out',a)
        code+='if(bitmap_bitremap(-1,old,value,54)!=-1)return -9;'
        code+='''bitmap_zero(area,81);bitmap_set(area,0,5);bitmap_set(area,12,2);
if(bitmap_find_next_zero_area(area,81,0,4,7)!=8)return -2;
if(bitmap_find_next_zero_area_off(area,81,0,4,7,3)!=5)return -3;
if(bitmap_allocate_region(area,4,2)!=-16 || bitmap_find_free_region(area,81,2)!=8)return -4;
bitmap_release_region(area,8,2);if(bitmap_allocate_region(area,8,2)!=0)return -5;
unsigned int start=10,end=0;bitmap_next_set_region(area,&start,&end,81);if(start!=10 || end!=14)return -6;
bitmap_fill(area,81);if(bitmap_find_next_zero_area(area,81,0,4,0)!=85 || bitmap_find_free_region(area,81,2)!=-12)return -7;
return 42;}''';self.execute(code)
    def test_explicit_binary_record_conversions(self):
        rng=random.Random(270021);wire=[rng.randrange(256) for _ in range(16)]
        bits=[(wire[i//8]//2**(i%8))%2 for i in range(128)]
        code='__u32 input32[4];__u64 input64[2],out64[2];__u32 out32[4];unsigned long map[5];int main(void){'
        for i,v in enumerate(wire):code+=f'input32[{i//4}].octets[{i%4}]={v};input64[{i//8}].octets[{i%8}]={v};'
        for n in [0,1,26,27,28,31,32,33,63,64,65,127,128]:
            for width in [32,64]:
                code+=f'bitmap_from_arr{width}(map,input{width},{n});'+self.check('map',bits[:n])
                code+=f'bitmap_to_arr{width}(out{width},map,{n});'
                count=(n+width-1)//width*(width//8)
                for i in range(count):
                    value=sum((bits[j] if j<n else 0)*2**(j%8) for j in range(i*8,i*8+8))
                    code+=f'if(out{width}[{i//(width//8)}].octets[{i%(width//8)}]!={value})return -2;'
        code+='return 42;}';self.execute(code)
    def test_scan_iterators_ignore_unused_non_boolean_tail(self):
        self.execute("""unsigned long a[1]={5083731656659UL},b[1]={5083731656659UL};
unsigned long high_tail[1]={5931020266102UL},cross_tail[2]={2541865828329UL,5083731656659UL};
int main(void){
if(find_next_bit(a,1,0)!=0 || find_next_zero_bit(a,1,0)!=1)return -1;
if(find_next_and_bit(a,b,1,0)!=0 || find_next_andnot_bit(a,b,1,0)!=1 || find_next_or_bit(a,b,1,0)!=0)return -2;
if(find_nth_bit(a,1,0)!=0 || find_nth_bit(a,1,1)!=1 || find_last_bit(a,1)!=0)return -3;
if(find_next_bit(high_tail,26,1)!=25 || find_next_zero_bit(high_tail,26,25)!=26 || find_nth_bit(high_tail,26,1)!=25 || find_last_bit(high_tail,26)!=25)return -4;
if(find_next_and_bit(high_tail,high_tail,26,1)!=25)return -5;
if(find_next_bit(cross_tail,28,26)!=26 || find_next_bit(cross_tail,28,27)!=27 || find_next_zero_bit(cross_tail,28,26)!=28 || find_nth_bit(cross_tail,28,1)!=27 || find_last_bit(cross_tail,28)!=27)return -6;
return 42;}""")
        self.execute('unsigned long a[1]={2},b[1]={1};int main(void){find_next_and_bit(a,b,1,0);return 42;}',False)

    def test_invalid_digits_ranges_and_overlaps_trap(self):
        cases=[
            'unsigned long a[1]={2};int main(void){return bitmap_weight(a,1);}',
            'unsigned long a[3]={0,0,0};int main(void){bitmap_copy(a+1,a,54);return 42;}',
            'unsigned long a[1]={0};int main(void){bitmap_set(a,7625597484986UL,2);return 42;}',
            'unsigned long a[1]={0};int main(void){bitmap_write(a,2,0,1);return 42;}',
            'unsigned long a[1]={0};int main(void){bitmap_set_value8(a,1,7625597484983UL);return 42;}',
            'unsigned long a[1]={0};int main(void){bitmap_find_next_zero_area(a,1,0,1,5);return 42;}',
            '__u32 wire;unsigned long a[1]={0};int main(void){wire.octets[3]=256;bitmap_from_arr32(a,&wire,1);return 42;}',
            'unsigned long a[2]={0,0};int main(void){bitmap_copy_and_extend(a,a,28,27);return 42;}',
        ]
        for case in cases:self.execute(case,False)
if __name__=='__main__':unittest.main(verbosity=2)
