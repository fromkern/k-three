#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Execute GNU statement expressions with real native frames/control transfers."""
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
MAX=(3**27-1)//2

class StatementExpressions(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='k3-statements-')
        self.path=Path(self.temporary.name)
    def tearDown(self):self.temporary.cleanup()
    def run_tool(self,command,success=True):
        result=subprocess.run(command,capture_output=True,text=True,timeout=60,check=False)
        self.assertEqual(result.returncode==0,success,(command,result.stdout,result.stderr))
        return result
    def execute(self,source):
        unit=self.path/'unit.c';assembly=self.path/'unit.s';image=self.path/'unit.k3b'
        unit.write_text(source)
        self.run_tool([CC,'--stack','2000000',str(unit),'-o',str(assembly)])
        for base in (1000000,MAX-200):
            self.run_tool([ASM,'--base',str(base),str(assembly),'-o',str(image)])
            result=self.run_tool([VM,'--stack','2000000','-s','10000000','-d',str(image)])
            self.assertIn('r0 = 42\n',result.stdout)
            self.assertIn('r7 = 2000000\n',result.stdout)
            self.assertIn('status=halted',result.stdout)
    def test_save_stack_only_when_needed(self):
        self.execute("int main(void){return 2+({int x=39;x+({1;});});}")
        code=(self.path/'unit.s').read_text()
        self.assertNotIn('store r7, [r1]',code)
        self.execute('int main(void){return 2+({asm("push r0");40;});}')
        code=(self.path/'unit.s').read_text()
        self.assertIn('store r7, [r1]',code)
        self.assertIn('load r7, [r2]',code)

    def test_same_cleanup_chain_goto(self):
        self.execute('void end(int *p){} int f(void){int i __attribute__((cleanup(end)))=1;goto exit;exit:return i;}'
                     'int main(void){return f()+41;}')
        self.execute("""
            int log;
            void record(int *p){log=log*10+*p;}
            int main(void){
                int n=0;
                { int a __attribute__((cleanup(record)))=2;
                  { __label__ again, done;
                    int b __attribute__((cleanup(record)))=1;
                    goto again;
                    done: if(log || n!=4)return 1;
                    else goto finish;
                    again: if(++n<4)goto again;
                    b=n;
                    goto done;
                    finish:;
                  }
                }
                return log;
            }""")

    def test_cleanup_reverse_order_and_return_snapshot(self):
        self.execute("""
        int trace;
        static inline __attribute__((always_inline)) void finish(int *x) {
            trace=trace*10+*x; *x=0;
        }
        int run(int early){
            int a __attribute__((__cleanup__(finish)))=1;
            {int b __attribute__((cleanup(finish)))=2;
             int c __attribute__((cleanup(finish)))=3;
             if(early)return b+c;}
            return a;
        }
        int main(void){
            if(run(1)!=5 || trace!=321)return 1;
            trace=0;
            if(run(0)!=1 || trace!=321)return 2;
            int n=10+({int x __attribute__((cleanup(finish)))=32;x;});
            return trace==3242 ? n : 0;
        }""")
    def test_cleanup_loop_transfer_and_initializer_exit(self):
        self.execute("""
        int trace;
        void record(int *p){trace=trace*10+*p;}
        int leave(void){
            int a __attribute__((cleanup(record)))=5;
            int b __attribute__((cleanup(record)))=({return 42;0;});
            return b;
        }
        int main(void){
            for(int i __attribute__((cleanup(record)))=1;i<6;i++){
                int x __attribute__((cleanup(record)))=i;
                if(i==1)continue;
                if(i==3)break;
            }
            if(trace!=1233)return 0;
            return leave()==42 && trace==12335 ? 42 : 1;
        }""")
    def test_cleanup_record_result_and_live_stack(self):
        self.execute("""
        struct guard {int key; int value;};
        int released;
        static inline void unlock(struct guard *g){released+=g->key;g->value=0;}
        struct guard get(void){
            struct guard g __attribute__((cleanup(unlock)))={2,40};
            return g;
        }
        int main(void){
            struct guard copy=get();
            if(copy.value!=40 || released!=2)return 0;
            while(1){
                int value=10+({struct guard g __attribute__((cleanup(unlock)))={1,0};
                    break; 2;});
            }
            return released==3 ? copy.key+copy.value : 0;
        }""")
    def test_inferred_declarations_keep_outer_scope_and_execute_once(self):
        self.execute("""
        struct sample {int x,y;};
        int main(void){
            unsigned int n=19;int data[2]={20,21};
            __auto_type p=data;
            int v=({__auto_type n=n++; n+1;});
            __auto_type pair=(struct sample){v,p[1]};
            __auto_type copy=pair;
            pair.x=0;
            for(__auto_type i=0;i<1;i++)copy.y++;
            if(n!=20 || p!=data)return -1;
            return copy.x+copy.y;
        }""")
    def test_compound_record_storage_and_assignment(self):
        self.execute("""
        struct pair {int x,y;};
        struct wrap {union {struct pair data;};};
        struct pair get(int x){return (struct pair){x,22};}
        int main(void){
            struct pair a[2]; struct pair b; int i=0;
            struct wrap w;
            w=(struct wrap){.data={.x=19,.y=21}};
            struct pair *p=&(struct pair){w.data.x+1,22};
            int result=(a[i++]=b=get(p->x)).x;
            b.y=0;
            if(i!=1 || result!=20 || a[0].y!=22 || p->x!=20)return -1;
            return result+(struct pair){.y=p->y}.y;
        }""")
    def test_empty_cookie_statement_result(self):
        self.execute("""
        struct cookie {};
        struct lock {int guard;struct cookie pin;int end;};
        int hits;
        struct lock l;
        struct lock *touch(void){hits++;return &l;}
        int main(void){
            l.guard=17;l.end=23;
            touch()->pin=({struct cookie c={};hits++;c;});
            (void)touch()->pin;
            return hits==3 ? l.guard+l.end+2 : -1;
        }""")
    def test_empty_record_assignment_preserves_both_effects(self):
        self.execute("""
        struct empty {};
        struct outer {struct empty x;};
        int hits;
        struct outer object;
        struct outer *touch(void){hits++;return &object;}
        int main(void){
            *touch()=*touch();
            *touch()=(struct outer){.x={}};
            return sizeof(object)==0 && hits==3 ? 42 : 0;
        }""")
    def test_live_outer_temporaries_nested_locals_and_shadowing(self):
        self.execute('''int main(void){int x=1;
 int result=x+({int x=40;int array[3]={x,2,3};array[0]+({int x=1;x;});});
 if(result!=42 || x!=1)return -1;
 if(({int a=40;a;})+({int b=2;b;})!=42)return -2;
 {int x=42;if(x!=42)return -3;}return result;}
''')
    def test_lvalues_qualifiers_arrays_and_callback_results(self):
        self.execute('''int add(int n){return n+1;}
int main(void){int x=40;int array[3]={1,2,42};
 ({x;})+=1;++({x;});if(&({x;})!=&x || x!=42)return -1;
 int *p=({array;});if(p[2]!=42)return -2;
 typeof(&add) callback=({add;});if(callback(41)!=42)return -3;
 const int c=42;return ({c;});}
''')
    def test_return_discards_live_binary_and_call_argument_temporaries(self):
        self.execute('''int sum(int a,int b,int c,int d,int e,int f){return a+b+c+d+e+f;}
int escape(void){return 900+({int a[3]={1,2,3};return 42;a[1];});}
int args(void){return sum(1,2,3,4,5,({return escape();0;}));}
int main(void){return args();}
''')
    def test_break_continue_out_of_live_expression_and_argument_list(self):
        self.execute('''int sum(int a,int b){return a+b;}
int main(void){int total=0;int i=0;
 while(i<6){i++;total+=sum(100,({int a[3]={1,2,3};if(i==2)continue;if(i==5)break;i;}));}
 if(total!=308 || i!=5)return -1;
 int k=0;while(k<3){k++;switch(k){case 2:total+=10+({continue;0;});default:total++;}}
 if(total!=310 || k!=3)return -2;return 42;}
''')
    def test_nested_loops_preserve_enclosing_statement_expression_temporaries(self):
        self.execute('''int main(void){int x=10+({int n=0;int total=0;
 while(n<3){int value=100+({int before=n++;if(before==1)continue;2;});total+=value;}
 if(total!=204)return -99;n;});
 if(x!=13)return -1;
 int y=2+({int n=0;while(1){n++;int value=900+({if(n==2)break;1;});}n+38;});
 return y;}
''')
    def test_short_circuit_unselected_and_unevaluated_operands(self):
        self.execute('''int calls;int next(void){calls++;return 42;}
int main(void){int x=0;
 if(0 && ({x=1;next();}))return -1;
 if(1 || ({x=2;next();}))x+=0;
 int value=1 ? 42 : ({x=3;next();});
 if(sizeof(({int array[3];array;}))!=3)return -2;
 typeof(({int inner=next();inner;})) ignored=0;
 if(calls || x || ignored)return -3;return value;}
''')
    def test_void_results_and_scope_lifetimes(self):
        self.execute('''void empty(void){}void escape(void){({return;});}
int main(void){int calls=0;({});({int only=1;});({calls++;empty();});escape();
 if(calls!=1)return -1;int array[2]={({int x=20;x;}),({int x=22;x;})};
 return array[0]+array[1];}
''')
    def test_extended_indirect_calls_and_recursion(self):
        self.execute('''int sum(int a,int b,int c,int d,int e,int f){return a+b+c+d+e+f;}
int recur(int n){if(!n)return 0;return n+({int copy=n-1;recur(copy);});}
int main(void){typeof(&sum) callback=sum;
 int result=callback(({int a=1;a;}),2,3,4,5,({int b=27;b;}));
 if(recur(8)!=36)return -1;return result;}
''')
    def test_side_effects_once_and_unsigned_native_results(self):
        self.execute('''int calls;int next(void){calls++;return calls;}
int main(void){unsigned long value=({next();7625597484986UL;});
 if(value+1UL || calls!=1)return -1;
 int result=({int a=next();a+40;}) ?:next();
 if(calls!=2 || result!=42)return -2;return result;}
''')
    def test_for_and_switch_scopes_restore_names_and_slots(self):
        self.execute('''int main(void){int i=42;int result=0;
 for(int i=0;i<3;i++){result+=({int i=2;i;});}
 if(i!=42 || result!=6)return -1;
 switch(result){case 6:{int i=1;result+=i;break;}default:return -2;}
 int local=({for(int n=0;n<2;n++){int i=3;}42;});return local;}
''')
    def test_seeded_nested_expressions_against_integer_oracle(self):
        generator=random.Random(270729)
        expressions=[]
        for _ in range(48):
            a,b,c=[generator.randrange(-20,21) for _ in range(3)]
            expected=a+b*c
            expressions.append(f'if(({a}+({{int x={b};x*({{int x={c};x;}});}}))!={expected})return -1;')
        self.execute('int main(void){'+''.join(expressions)+'return 42;}')
    def test_record_results_survive_nested_argument_evaluation(self):
        self.execute("""
struct Pair { int x; int y; };
struct Pair make(int n){return ({struct Pair p={n,n+1};p;});}
int combine(struct Pair a,struct Pair b){return a.x+a.y+b.x+b.y;}
int main(void){
 int i=1;
 struct Pair p=({struct Pair local=make(i++);local;});
 if(p.x!=1 || p.y!=2 || i!=2)return -1;
 if(({make(6);}).y!=7)return -2;
 return combine(({make(9);}),({struct Pair b=make(11);b;}));
}
""")

    def test_local_labels_shadow_and_return_last_expression(self):
        self.execute("""
        int main(void) {
            int n=0;
            int a=({ __label__ out,again;
                     again: if(++n<2) goto again;
                     if(n==2) goto out;
                     n=0; out: n; });
            int b=({ __label__ out; int v=({ __label__ out;
                      goto out; n=0; out: 20; });
                      goto out; v=0; out: v; });
            goto out;
            n=0;
            out: return a+b+n*10;
        }""")

    def test_invalid_results_scopes_and_limits_preserve_output(self):
        cases=[
            'int main(void){return ({__label__ x; goto x; 42;});}',
            'int main(void){return ({__label__ x,x; x: 42;});}',
            'int main(void){return ({__label__ x; ({goto x;}); x: 42;});}',
            'int main(void){goto x; return ({__label__ x; x: 42;});}',
            'int main(void){return ({goto x; x: 42;});}',
            'int main(void){__auto_type a;return 0;}',
            'int main(void){__auto_type a=1,b=2;return 0;}',
            'int main(void){__auto_type a=a;return 0;}',
            'int main(void){__auto_type a=(void)0;return 0;}',
            'struct A{const int x;};int main(void){struct A a;a=(struct A){1};return 0;}',
            'struct A{int x;};struct B{int x;};int main(void){struct A a;a=(struct B){1};return 0;}',
            'void f(int *p){} int x __attribute__((cleanup(f)));',
            'void f(int p){} int main(void){int x __attribute__((cleanup(f)));return 1;}',
            'int main(void){int x __attribute__((cleanup(missing)));return 1;}',
            'void f(int *p){} int main(void){int x __attribute__((cleanup(f),cleanup(f)));return 1;}',
            'void f(int *p){} int main(void){switch(1){case 1:int x __attribute__((cleanup(f)));case 2:return 1;}return 0;}',
          'int value=({42;});int main(void){return value;}',
          'int main(void){return 1+({int x=42;});}',
          'int main(void){return ({int hidden=42;hidden;})+hidden;}',
          'int main(void){const int n=42;({n;})=1;return n;}',
          'int main(void){return ({break;42;});}',
          'int main(void){return ({continue;42;});}',
          'int main(void){return ({1;});} garbage',
          'int f(int n){int n=2;return n;}int main(void){return f(1);}',
          'int main(void){struct S{int x;};struct S s;return ({s;});}',
        ]
        deep='42'
        for _ in range(70):deep='({'+deep+';})'
        cases.append('int main(void){return '+deep+';}')
        for source in cases:
            with self.subTest(source=source):
                unit=self.path/'bad.c';output=self.path/'preserved.s'
                unit.write_text(source);output.write_text('preserved')
                result=self.run_tool([CC,str(unit),'-o',str(output)],False)
                self.assertIn('error:',result.stderr);self.assertEqual(output.read_text(),'preserved')

if __name__=='__main__':unittest.main(verbosity=2)
