#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise native variadic calls, cursor lifetime and fixed ABI compatibility."""
from pathlib import Path
import os, subprocess, tempfile, unittest

ROOT = Path(__file__).resolve().parents[1]
CC = os.environ.get('K3CC', str(ROOT / 'build/k3cc'))
ASM = os.environ.get('K3ASM', str(ROOT / 'build/k3asm'))
VM = os.environ.get('K3VM', str(ROOT / 'build/k3vm'))
M = (3**27 - 1)//2
PRELUDE = '''typedef __builtin_va_list va_list;
#define va_start(v,l) __builtin_va_start(v,l)
#define va_arg(v,t) __builtin_va_arg(v,t)
#define va_copy(d,s) __builtin_va_copy(d,s)
#define va_end(v) __builtin_va_end(v)
'''

class NativeVariadic(unittest.TestCase):
    def tool(self, args, good=True):
        p = subprocess.run(list(map(str, args)), capture_output=True, text=True, timeout=180)
        self.assertEqual(p.returncode == 0, good, (args, p.stdout, p.stderr))
        return p

    def execute(self, body, good=True):
        with tempfile.TemporaryDirectory(prefix='k3-va-') as directory:
            work = Path(directory)
            source = work/'probe.c'; source.write_text(PRELUDE + body)
            preprocessed = work/'probe.i'
            self.tool(['cc','-E','-P','-nostdinc',source,'-o',preprocessed])
            # Also exercise stack/frame addresses in the negative encoding half.
            for base, stack in [(1000000, 2000000), (M+1000, M+2000000)]:
                assembly = work/'guest.s'; image = work/'guest.k3b'
                self.tool([CC, '--stack', stack, preprocessed, '-o', assembly])
                self.tool([ASM, '--base', base, assembly, '-o', image])
                p = self.tool([VM, '--stack', stack, '-s', '10000000', '-d', image], good)
                if good:
                    self.assertIn('r0 = 42\n', p.stdout)
                    self.assertIn(f'r7 = {stack if stack <= M else stack-3**27}\n', p.stdout)
                else:
                    self.assertEqual(p.returncode, 2)
                    self.assertIn('reason=explicit', p.stdout)

    def test_every_named_arity_and_register_stack_boundary(self):
        code = ''
        for n in range(1, 17):
            parameters = ','.join('int p'+str(i) for i in range(n))
            code += f'int f{n}({parameters},...){{va_list ap;va_start(ap,p{n-1});int s=0;'
            for i in range(n): code += f'if(p{i}!={i+1})return -1;'
            for i in range(n, 16): code += 's+=va_arg(ap,int);'
            code += f'va_end(ap);return s=={sum(range(n+1,17))};}}\n'
        code += 'int main(void){'
        for n in range(1, 17):
            code += f'if(!f{n}('+','.join(map(str, range(1, 17)))+'))return -2;'
        self.execute(code+'return 42;}')

    def test_default_promotions_and_full_width_types(self):
        self.execute('''enum E{VALUE=81};
_Static_assert(sizeof(va_list)==3,"cursor storage");
_Static_assert(_Alignof(va_list)==1,"native cursor alignment");
int inspect(unsigned char last,...){va_list ap;va_start(ap,last);
if(last!=19682 || va_arg(ap,int)!=-9841 || va_arg(ap,int)!=19682 ||
va_arg(ap,int)!=-193710244 || va_arg(ap,int)!=387420488 ||
va_arg(ap,int)!=1 || va_arg(ap,int)!=81)return -1;
if(va_arg(ap,long)!=-3812798742493L || va_arg(ap,unsigned long)!=7625597484986UL)return -2;
int *p=va_arg(ap,int *);if(*p!=42 || va_arg(ap,void *)!=(void *)p)return -3;
int (*f)(void)=va_arg(ap,int (*)(void));va_end(ap);return f();}
int answer(void){return 42;}
int main(void){char c=-9841;unsigned char uc=19682;short s=-193710244;unsigned short us=387420488;
_Bool b=1;enum E e=VALUE;int value=42;
return inspect(uc,c,uc,s,us,b,e,-3812798742493L,7625597484986UL,&value,(void *)&value,answer);}''')

    def test_copy_alias_helpers_nested_calls_and_restarts(self):
        self.execute('''int calls;va_list *pick(va_list *p){calls++;return p;}
int consume(va_list ap){return va_arg(ap,int);}
int recursive(int depth,...){va_list ap,cp;va_start(ap,depth);
va_copy(*pick(&cp),*pick(&ap));int a=consume(ap);int b=va_arg(cp,int);
if(a!=b)return -1;va_copy(ap,ap);
int nested=depth ? recursive(depth-1,1,2,3,4,5) : 0;
int i=0;while(i<4){if(va_arg(ap,int)!=i+2)return -2;i++;}
va_end(ap);va_end(cp);va_start(ap,depth);if(va_arg(ap,int)!=1)return -3;va_end(ap);
return nested+1;}
int main(void){int n=recursive(3,1,2,3,4,5);if(n!=4 || calls!=8)return -4;return 42;}''')

    def test_indirect_calls_and_fixed_calls_remain_compatible(self):
        self.execute('''int fixed(int a,int b,int c,int d,int e,int f){return a+b+c+d+e+f;}
int total(int n,...){va_list ap;va_start(ap,n);int s=0;while(n){s+=va_arg(ap,int);n--;}va_end(ap);return s;}
typedef int (*callback)(int,...);callback table[1]={total};
int main(void){if(table[0](6,1,2,3,4,5,6)!=21 || table[0](0)!=0)return -1;
if(fixed(1,2,3,4,5,27)!=42)return -2;return 42;}''')

    def test_separate_translation_units_and_shared_cursor(self):
        with tempfile.TemporaryDirectory(prefix='k3-va-objects-') as directory:
            work=Path(directory)
            sources=[
                'int take(va_list ap){return va_arg(ap,int);}',
                'int take(va_list ap);int total(int n,...){va_list ap,cp;va_start(ap,n);va_copy(cp,ap);int s=0;while(n){s+=take(ap);n--;}if(take(cp)!=1)return -1;va_end(cp);va_end(ap);return s;}',
                'int total(int,...);int main(void){int (*f)(int,...)=total;return f(9,1,2,3,4,5,6,7,8,6);}'
            ]
            objects=[]
            for i, body in enumerate(sources):
                source=work/f'unit{i}.c';source.write_text(PRELUDE+body)
                obj=work/f'unit{i}.o'
                self.tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj])
                objects.append(obj)
            start=work/'start.s';start.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
            entry=work/'start.o';self.tool([ASM,'-r',start,'-o',entry])
            for base in [1000000,M+1000]:
                image=work/'guest.k3b'
                self.tool(['python3',ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,entry,*objects,'-o',image])
                result=self.tool([VM,'--stack','2000000','-s','10000000','-d',image])
                self.assertIn('r0 = 42\n',result.stdout)
                self.assertIn('r7 = 2000000\n',result.stdout)

    def test_ended_and_exhausted_cursors_trap(self):
        for action in ['va_arg(ap,int);', 'va_copy(cp,ap);', 'va_end(ap);']:
            self.execute('int f(int n,...){va_list ap,cp;va_start(ap,n);va_end(ap);'+action+'return 42;}int main(void){return f(0);}', False)
        self.execute('int f(int n,...){va_list ap;va_start(ap,n);int i=0;while(i<16){va_arg(ap,int);i++;}return 42;}int main(void){return f(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15);}', False)

    def test_invalid_contracts_diagnose_and_preserve_output(self):
        cases = [
            'int f(...){return 0;}',
            'int main(void){va_list ap;va_start(ap,0);return 0;}',
            'int f(int a,int b,...){va_list ap;va_start(ap,a);return 0;}',
            'int f(int a,...){int ap;va_start(ap,a);return 0;}',
            'int f(int a,...){va_list ap;va_start(ap,a);return va_arg(ap,char);}',
            'struct S{int a;};int f(int a,...){va_list ap;va_start(ap,a);va_arg(ap,struct S);return 0;}',
            'int f(int,...);int f(int);',
            'int f(int,...);int main(void){return f();}',
            'int f(int,...);int (*p)(int)=f;',
            'int f(int,...);int main(void){int (*p)(int,...)=f;return p();}',
            'struct S{int a;} __attribute__((aligned(2)));',
        ]
        with tempfile.TemporaryDirectory(prefix='k3-va-invalid-') as directory:
            work=Path(directory)
            for body in cases:
                source=work/'probe.c';source.write_text(PRELUDE+body)
                output=work/'guest.s';output.write_text('preserve')
                preprocessed=work/'probe.i'
                self.tool(['cc','-E','-P','-nostdinc',source,'-o',preprocessed])
                self.tool([CC,preprocessed,'-o',output],False)
                self.assertEqual(output.read_text(),'preserve')

if __name__ == '__main__': unittest.main(verbosity=2)
