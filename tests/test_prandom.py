#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Verify the explicit fixed-binary PRNG algorithm boundary against upstream formulas."""
from pathlib import Path
import os,random,subprocess,sys,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1];R=3**27;M=(R-1)//2
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class NativePrandom(unittest.TestCase):
    def tool(self,args,good=True):
        p=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=180)
        self.assertEqual(p.returncode==0,good,(args,p.stdout,p.stderr));return p
    def execute(self,body,good=True):
        with tempfile.TemporaryDirectory(prefix='k3-task-flags-') as directory:
            work=Path(directory);source=work/'probe.c';source.write_text('#include <asm/k3_prandom.h>\n'+body)
            objects=[]
            units=[source,ROOT/'linux/arch/k3/lib/prandom_binary.c',ROOT/'linux/arch/k3/lib/random_math.c']
            for i,unit in enumerate(units):
                obj=work/f'unit{i}.o';self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections','-I'+str(ROOT/'linux/arch/k3/include'),'-I'+str(ROOT/'linux/native/include'),unit,'-o',obj]);objects.append(obj)
            entry=work/'start.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n');start=work/'start.o';self.tool([ASM,'-r',entry,'-o',start])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b';self.tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
                p=self.tool([VM,'--control','--stack','2000000','-s','100000000','-d',image],good)
                if good:self.assertIn('r0 = 42\n',p.stdout);self.assertIn('r7 = 2000000\n',p.stdout)
                else:self.assertEqual(p.returncode,2);self.assertIn('reason=explicit',p.stdout)
    def test_seeded_sequences_and_lcg_against_upstream_algorithm(self):
        mask=2**32-1
        def init(seed):
            i=((seed>>32)^(seed<<10)^seed)&mask
            return [i+m if i<m else i for m in [2,8,16,128]]
        def step(state):
            values=[]
            for x,a,b,c,d in zip(state,[6,2,13,3],[13,27,21,12],[4294967294,4294967288,4294967280,4294967168],[18,2,7,13]):
                values.append((((x&c)<<d)&mask)^((((x<<a)&mask)^x)>>b))
            return values,values[0]^values[1]^values[2]^values[3]
        def put(name,n,cells):return ''.join(f'{name}.octets[{i}]={(n//256**i)%256};' for i in range(cells))
        def check(name,n):return ''.join(f'if({name}.octets[{i}]!={(n//256**i)%256})return -1;' for i in range(4))
        code='struct rnd_state state;__u64 seed;__u32 out,lcg;int main(void){'
        for seed in [0,2**64-1,0x123456789abcdef0]:
            state=init(seed);code+=put('seed',seed,8)+'k3_prandom_seed_state(&state,&seed);'
            for name,value in zip(['s1','s2','s3','s4'],state):code+=check('state.'+name,value)
            for _ in range(4):
                state,value=step(state);code+='k3_prandom_u32_state(&state,&out);'+check('out',value)
                for name,n in zip(['s1','s2','s3','s4'],state):code+=check('state.'+name,n)
        # Exercise independent entropy words and the ten-step Linux warmup
        # without substituting a test provider for the kernel RNG.
        full='struct rnd_state state;__u32 seeds[4];__u32 out;int main(void){'
        for seeds in [(1,7,15,127),(2,8,16,128),(mask,0x76543210,0x12345678,0)]:
            for i,x in enumerate(seeds):full+=put('seeds[%d]'%i,x,4)
            full+='k3_prandom_initialize_full(&state,seeds);'
            state=[x+m if x<m else x for x,m in zip(seeds,(2,8,16,128))]
            for _ in range(10):state,_=step(state)
            for name,x in zip(['s1','s2','s3','s4'],state):full+=check('state.'+name,x)
            state,value=step(state)
            full+='k3_prandom_u32_state(&state,&out);'+check('out',value)
        self.execute(full+'return 42;}')
        for value in [0,1,2**31,2**32-1,123456789]:
            code+=put('lcg',value,4)+'k3_next_pseudo_random32(&lcg,&lcg);'+check('lcg',(value*1664525+1013904223)&mask)
        code+='return 42;}';self.execute(code)
    def test_invalid_records_and_state_output_alias_trap(self):
        self.execute('struct rnd_state state;__u64 seed;int main(void){seed.octets[7]=256;k3_prandom_seed_state(&state,&seed);return 42;}',False)
        self.execute('struct rnd_state state;__u32 out;int main(void){state.s4.octets[3]=256;k3_prandom_u32_state(&state,&out);return 42;}',False)
        self.execute('struct rnd_state state;int main(void){k3_prandom_u32_state(&state,&state.s3);return 42;}',False)
if __name__=='__main__':unittest.main(verbosity=2)
