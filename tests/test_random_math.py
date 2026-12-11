#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Test pure RNG rejection/record mathematics; no entropy provider is mocked."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativeRandomMath(unittest.TestCase):
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,body,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-linux-bitmap-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text('#include <asm/k3_random.h>\n'+body)
            objects=[]
            units=[source,ROOT/'linux/arch/k3/lib/random_math.c']
            for i,unit in enumerate(units):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'start.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n');start=work/'start.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
    def test_native_nine_trit_byte_rejection(self):
        self.assertEqual((65536-6487)%19683,0)
        populations=[0]*19683
        for sample in range(6487,65536):populations[sample%19683]+=1
        self.assertEqual(set(populations),{3})
        samples=[0,1,6486,6487,19682,19683,26169,26170,45852,45853,65535]
        rng=random.Random(900027);samples += [rng.randrange(65536) for _ in range(30)]
        code='unsigned char raw[2];int main(void){unsigned char out=123;'
        for sample in samples:
            good=sample>=6487
            code+=f'raw[0]={sample%256};raw[1]={sample//256};out=123;if(k3_random_tryte_candidate(raw,&out)!={int(good)} || out!={sample%19683 if good else 123})return -1;'
        code+='raw[0]=256;out=123;if(k3_random_tryte_candidate(raw,&out)!=-1 || out!=123)return -2;'
        code+='raw[0]=0;raw[1]=256;out=123;if(k3_random_tryte_candidate(raw,&out)!=-1 || out!=123)return -3;return 42;}'
        self.execute(code)
    def test_word_rejection_and_record_validation(self):
        samples=[0,1,M,M+1,R-2,R-1,R,R+1,2**43-1,2**40*7]
        rng=random.Random(270020);samples += [rng.randrange(2**43) for _ in range(24)]
        code='unsigned char bytes[6],cell[1];int main(void){unsigned long out=123;'
        for n in samples:
            raw=[(n//256**i)%256 for i in range(6)]
            code+=''.join(f'bytes[{i}]={v};' for i,v in enumerate(raw))+'out=123;'
            status=int(n<R);expected=n if status else 123
            code+=f'if(k3_random_word_candidate(bytes,&out)!={status} || out!={expected}UL)return -1;'
            if status:code+=f'*(unsigned long *)cell=out;if(cell[0]!={n%19683} || *(unsigned long *)cell!=out)return -4;'
        # Discarding the high five bits of the final octet is exact because
        # every 43-bit candidate has 32 preimages among uniform six octets.
        code+='bytes[0]=0;bytes[1]=0;bytes[2]=0;bytes[3]=0;bytes[4]=0;'
        for top in range(0,256,8):code+=f'bytes[5]={top};if(k3_random_word_candidate(bytes,&out)!=1 || out!=0)return -2;'
        for i in range(6):
            code+='bytes[0]=0;bytes[1]=0;bytes[2]=0;bytes[3]=0;bytes[4]=0;bytes[5]=0;'+f'bytes[{i}]=256;out=123;if(k3_random_word_candidate(bytes,&out)!=-1 || out!=123)return -3;'
        code+='return 42;}';self.execute(code)
    def test_native_unbiased_reduction_against_integer_oracle(self):
        rng=random.Random(270021);bounds=[1,2,3,27,81,65537,2**32,M,M+1,R-2,R-1]+[rng.randrange(1,R) for _ in range(12)]
        code='int main(void){unsigned long out=123;'
        for bound in bounds:
            threshold=R%bound
            samples={0,1,M,M+1,R-1,threshold}
            if threshold:samples.add(threshold-1)
            for n in sorted(samples):
                good=n>=threshold;code+='out=123;'+f'if(k3_random_below_candidate({n}UL,{bound}UL,&out)!={int(good)} || out!={n%bound if good else 123}UL)return -1;'
            self.assertEqual((R-threshold)%bound,0)
        code+='out=123;if(k3_random_below_candidate(1,0,&out)!=-1 || out!=123)return -2;return 42;}';self.execute(code)
    def test_binary32_unbiased_reduction_at_explicit_boundary(self):
        domain=2**32;bounds=[1,2,3,27,65537,2**31,2**31+1,domain-1,domain]
        code='int main(void){unsigned long out=123;'
        for bound in bounds:
            threshold=domain%bound;samples={0,1,2**31,domain-1,threshold}
            if threshold:samples.add(threshold-1)
            for sample in sorted(samples):
                good=sample>=threshold
                code+='out=123;'+f'if(k3_random_binary32_below_candidate({sample}UL,{bound}UL,&out)!={int(good)} || out!={sample%bound if good else 123}UL)return -1;'
            self.assertEqual((domain-threshold)%bound,0)
        for sample,bound in [(1,0),(1,domain+1),(domain,3),(R-1,3)]:
            code+='out=123;'+f'if(k3_random_binary32_below_candidate({sample}UL,{bound}UL,&out)!=-1 || out!=123)return -2;'
        code+='return 42;}';self.execute(code)
    def test_binary32_explicit_value_decode(self):
        values=[0,1,255,256,65535,2**31,2**32-1];rng=random.Random(320020);values += [rng.randrange(2**32) for _ in range(24)]
        code='unsigned char bytes[4];int main(void){unsigned long out=123;'
        for n in values:
            code+=''.join(f'bytes[{i}]={(n//256**i)%256};' for i in range(4))+f'if(k3_random_binary32_candidate(bytes,&out)!=1 || out!={n}UL)return -1;'
        code+='bytes[3]=256;out=123;if(k3_random_binary32_candidate(bytes,&out)!=-1 || out!=123)return -2;return 42;}';self.execute(code)
    def test_legacy_scalar_rng_calls_require_explicit_boundary(self):
        calls=['get_random_u8()','get_random_u16()','get_random_u32()',
               'get_random_u64()','get_random_u32_below(27)',
               'get_random_u32_above(1)','get_random_u32_inclusive(1,27)']
        with tempfile.TemporaryDirectory(prefix='k3-random-abi-') as directory:
            work=Path(directory)
            for i,call in enumerate(calls):
                unit=work/f'{i}.c';unit.write_text('#include <asm/k3_random.h>\nint main(void){return '+call+';}')
                out=work/f'{i}.s';out.write_text('preserve')
                result=self.tool([ROOT/'tools/k3-linux-cc','-S','-I'+str(ROOT/'linux/arch/k3/include'),unit,'-o',out],False)
                self.assertIn('binary RNG aggregates require explicit',result.stderr)
                self.assertEqual(out.read_text(),'preserve')
if __name__=='__main__':unittest.main(verbosity=2)
