#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native constant expressions, enum visibility and unevaluated GNU typeof."""
from pathlib import Path
import os
import random
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
R=3**27
MAX=(R-1)//2

class ConstantExpressions(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='k3-constants-')
        self.path=Path(self.temporary.name)
    def tearDown(self):self.temporary.cleanup()
    def execute(self,source,base=1000000):
        unit=self.path/'unit.c';assembly=self.path/'unit.s';image=self.path/'unit.k3b'
        unit.write_text(source)
        for command in ([CC,'--stack','2000000',str(unit),'-o',str(assembly)],
                        [ASM,'--base',str(base),str(assembly),'-o',str(image)],
                        [VM,'--stack','2000000','-s','30000000','-d',str(image)]):
            completed=subprocess.run(command,capture_output=True,text=True,timeout=120,check=False)
            self.assertEqual(completed.returncode,0,(command,completed.stdout,completed.stderr))
        self.assertIn('r0 = 42\n',completed.stdout)
        self.assertIn('r7 = 2000000\n',completed.stdout)
        self.assertIn('status=halted',completed.stdout)
    def test_generic_default_in_switch_arm(self):
        self.execute('''int pick(int n) {
 switch(n) {
 case 1: return _Generic(n, int: 40, default: 0);
 case 2: return 1 + _Generic(&n, int: 0, default: _Generic(n, int: 1, default: 4));
 default: return -1;
 }}
int main(void) {return pick(1) + pick(2) + pick(0) + 1;}''')
    def test_enums_array_bounds_and_case_expressions(self):
        self.execute('''enum State{ZERO,PAGE=1<<6,NEXT=PAGE+1,LAST=3812798742493,};
int data[PAGE/243]={1+2,9/3,0 && (1/0)};
int main(void){enum State state=NEXT;
 if(sizeof(state)!=1 || sizeof(data)!=3 || data[0]!=3 || data[1]!=3)return -1;
 switch(state){case ZERO:return -2;case PAGE+1:return 42;default:return -3;}}
''')
    def test_typeof_preserves_qualifiers_arrays_and_callback_types(self):
        self.execute('''int calls;int plus(int n){calls++;return n+1;}
int main(void){const int value=42;typeof(value) copy=value;
 int n=1;__typeof__(n++) unchanged=0;
 const int original[2]={20,22};typeof(original) array={20,22};
 typeof(&plus) callback=plus;
 typeof(unsigned long) natural=7625597484986UL;
 if(n!=1 || copy!=42 || sizeof(array)!=2)return -1;
 if(array[0]+array[1]!=42 || natural+1UL!=0UL)return -2;
 return callback(41);}
''')
    def test_folded_natural_arithmetic_against_independent_integer_oracle(self):
        generator=random.Random(2703)
        pairs=[(R-1,R-1),(MAX,MAX+1),(0,R-1),(R-1,3),(3**26,2)]
        pairs += [(generator.randrange(R),generator.randrange(1,R)) for _ in range(43)]
        source='\n'.join([
          f'unsigned long a[{len(pairs)}]={{{",".join(str(a)+"UL" for a,b in pairs)}}};',
          f'unsigned long b[{len(pairs)}]={{{",".join(str(b)+"UL" for a,b in pairs)}}};',
          f'unsigned long product[{len(pairs)}]={{{",".join(f"({a}UL*{b}UL)" for a,b in pairs)}}};',
          f'unsigned long expected[{len(pairs)}]={{{",".join(str(a*b%R)+"UL" for a,b in pairs)}}};'])
        source+=f'''\nint main(void){{int i=0;while(i<{len(pairs)}){{
 if(product[i]!=expected[i] || a[i]*b[i]!=expected[i])return i+100;i++;}}
 if((7625597484986UL>>0)!=7625597484986UL)return -1;
 return 42;}}
'''
        for base in (1000000,MAX+1000):
            with self.subTest(base=base):self.execute(source,base)
    def test_unsigned_runtime_does_not_capture_user_enumerators(self):
        self.execute('''enum {a=10,b=20,quotient=30,result=40};
unsigned product(unsigned x,unsigned y){return x*y;}
int main(void){return product(a,b)/5U+2;}
''')
    def test_native_shift_rounding_and_short_circuit_constants(self):
        self.execute('''enum{FIRST=(-4)>>1,SECOND=(-5)>>1,STEP=1<<3};
int safe=1 ? 42 : 1/0;
unsigned long zero=7625597484986UL>>27;
int main(void){if(FIRST!=-1 || SECOND!=-2 || STEP!=27 || zero!=0U)return -1;
 return safe;}
''')
    def test_invalid_constants_and_visibility_preserve_output(self):
        cases={
          'duplicate_enumerator':'enum{A=1,A=2};int main(){return 0;}',
          'implicit_overflow':f'enum{{A={MAX},B}};int main(){{return 0;}}',
          'unsigned_enum_range':f'enum{{A={R-1}U}};int main(){{return 0;}}',
          'signed_sum':f'int value={MAX}+1;int main(){{return 0;}}',
          'signed_product':f'int value={MAX}*{MAX};int main(){{return 0;}}',
          'signed_shift':f'int value={MAX}<<1;int main(){{return 0;}}',
          'constant_zero_divisor':'int value=1/0;int main(){return 0;}',
          'incomplete_enum':'enum Incomplete;enum Incomplete object;int main(){return 0;}',
          'tag_collision':'enum E{A};struct E{int x;};int main(){return 0;}',
          'tag_collision_reverse':'struct E{int x;};enum E{A};int main(){return 0;}',
          'enum_scope':'int f(){enum{HIDDEN=42};return HIDDEN;}int main(){return HIDDEN;}',
          'typeof_const':'int main(){const int n=1;typeof(n) copy=2;copy=3;return copy;}',
          'duplicate_case':'enum{A=1,B=1};int main(){switch(1){case A:return 1;case B:return 2;}return 0;}',
          'duplicate_default':'int main(){switch(1){default:return _Generic(1,default:1);default:return 2;}}',
          'nonconstant_array':'int main(){int n=2;int values[n];return 0;}',
          'nonconstant_enum':'int variable;enum{A=variable};int main(){return 0;}',
        }
        for name,source in cases.items():
            with self.subTest(name=name):
                unit=self.path/'invalid.c';output=self.path/'protected.s'
                unit.write_text(source);output.write_text('preserved')
                completed=subprocess.run([CC,str(unit),'-o',str(output)],capture_output=True,text=True,timeout=30,check=False)
                self.assertNotEqual(completed.returncode,0,(name,completed.stdout))
                self.assertIn('error:',completed.stderr)
                self.assertEqual(output.read_text(),'preserved')
                self.assertEqual(completed.stdout,'')

if __name__=='__main__':unittest.main(verbosity=2)
