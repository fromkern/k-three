#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Execute native typed lvalues and reject qualifier/void/signature misuse."""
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

class NativeTypes(unittest.TestCase):
    def test_long_sectioned_enum_names_keep_distinct_suffixes(self):
        source=self.path/'long.c'
        asm=self.path/'long.s'
        stem='ETHTOOL_C33_PSE_EXT_SUBSTATE_POWER_NOT_AVAILABLE_PORT_PW_LIMIT_'
        a,b=stem+'EXCEEDS_CONTROLLER_BUDGET',stem+'EXCEEDS_PORT_BUDGET'
        source.write_text(f'enum E {{{a}=19,{b}=23}};\n'
                          f'_Static_assert({a}+{b}==42,"distinct");\n'
                          f'int read_pair(void){{return {a}+{b};}}\n')
        cmd=[CC,'--sections','--link-symbols','--no-startup',str(source),'-o',str(asm)]
        result=self.run_tool(cmd)
        self.assertEqual(result.returncode,0,result.stderr)
        source.write_text('enum E {'+'a'*96+'};\n')
        result=self.run_tool(cmd)
        self.assertNotEqual(result.returncode,0)
        self.assertIn('identifier exceeds',result.stderr)

    def test_sectioned_type_indices_survive_large_header(self):
        # The two record tags and one derived pointer per row need over
        # 4096 type descriptors, still within the kernel record budget.
        source=self.path/'records.c'
        asm=self.path/'records.s'
        records=''.join(f'struct D{i} {{ int v; }}; struct P{i} {{ struct D{i} *ptr; }};\n'
                        for i in range(1450))
        source.write_text(records + 'int read_pair(struct P0 *a,struct P1449 *b)'
                          '{return a->ptr->v + b->ptr->v;}\n')
        cmd=[CC,'--sections','--link-symbols','--no-startup',str(source),'-o',str(asm)]
        result=self.run_tool(cmd)
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertIn('fn_read_pair:',asm.read_text())
        source.write_text(records + 'struct D0 *bad(struct P1449 *p){return p->ptr;}\n')
        result=self.run_tool(cmd)
        self.assertNotEqual(result.returncode,0)
        self.assertIn('incompatible return',result.stderr)

    def test_scalar_scratch_survives_wrap_and_postfix(self):
        self.execute("""
struct Pair { int first; int second; };
int calls;
int *locate(int *p){calls++;return p;}
int main(void){
 volatile unsigned x=7625597484986UL;
 unsigned old=x++;
 if(old!=7625597484986UL || x!=0)return 1;
 struct Pair *p=(struct Pair *)3812798742493UL;
 struct Pair *before=p++;
 if((unsigned long)before!=3812798742493UL || (unsigned long)p!=3812798742495UL)return 2;
 int a[2];int i=0;int v=39;
 *locate(&a[i++])=v;
 *locate(&a[0])+=3;
 if(i!=1 || calls!=2)return 3;
 return a[0];
}
""")
    def setUp(self):
        self.directory=tempfile.TemporaryDirectory(prefix='k3-types-')
        self.path=Path(self.directory.name)
    def tearDown(self): self.directory.cleanup()
    def run_tool(self,command):
        return subprocess.run(command,capture_output=True,text=True,timeout=30,check=False)
    def execute(self,source,result=42,base=10000):
        c=self.path/'unit.c';assembly=self.path/'unit.s';image=self.path/'unit.k3b'
        c.write_text(source)
        for command in ([CC,str(c),'-o',str(assembly)],
                        [ASM,'--base',str(base),str(assembly),'-o',str(image)]):
            completed=self.run_tool(command)
            self.assertEqual(completed.returncode,0,(command,completed.stderr))
        completed=self.run_tool([VM,'-d','-s','2000000',str(image)])
        self.assertEqual(completed.returncode,0,completed.stdout+completed.stderr)
        self.assertIn(f'r0 = {result}\n',completed.stdout)
        self.assertIn('r7 = 6560\n',completed.stdout)
        self.assertIn('status=halted',completed.stdout)
    def test_local_branches_and_terminal_arms(self):
        self.execute("""
int choose(int i) {
 if (i<0) return -1;
 else if (i) return 41;
 else return 1;
}
int main(void) {
 int n=0;
 while (n<3) { ++n; if(n==2)continue; if(n>2)break; }
 if(choose(-1)!=-1)return 0;
 return choose(n)+choose(0);
}""",base=3**27//2+1000)
        asm=(self.path/'unit.s').read_text()
        self.assertIn('    brz r5, .L',asm)
        self.assertNotIn('    ret\n    mov r7, r3\n    ret',asm)

    def test_register_suffix_reads_after_nested_side_effects(self):
        self.execute("""
struct pair { int pad; int value; };
volatile int cell;
int step(void) { cell=12; return 3; }
int combine(int a,int b,int *c,int d){return (a+b+*c+d);}
int probe(struct pair *p,int a,int b,int c){return p->value+a+b+c;}
int main(void){
 struct pair pair;
 pair.value=15;
 if(combine(step(),cell,&pair.value,12)!=42)return 1;
 return probe(&pair,cell,3,12);
}""")
        asm=(self.path/'unit.s').read_text()
        self.assertIn('    ldi r4, #12',asm)

    def test_nested_frame_and_indirect_stores(self):
        self.execute("""
struct inner { int pad; int value; };
struct outer { int pad; struct inner inside; };
struct outer global;
int calls;
struct outer *pick(void){ ++calls; return &global; }
int read_copy(struct outer record){return record.inside.value;}
int main(void){
 struct outer frame;
 frame.inside.value=40;
 pick()->inside.value=read_copy(frame)+1;
 if(calls!=1 || global.inside.value!=41) return -1;
 frame.inside.value=global.inside.value+1;
 return frame.inside.value;
}""")
    def test_trit_projection_at_balanced_limits(self):
        # Use runtime arguments so that constant folding cannot hide the
        # conversion at either end of the balanced register range.
        src=["int check(int x,int c,int u,int s,int v){"
             "return (char)x==c && (unsigned char)x==u && "
             "(short)x==s && (unsigned short)x==v;}",
             "int main(void){"]
        for power in (9,18,27):
            half=3**power//2
            for x in (half,half-1,-half,1-half,0,1,-1):
                values=[x]
                for width in (9,18):
                    radix=3**width
                    values.extend([(x+radix//2)%radix-radix//2,x%radix])
                src.append("if(!check("+",".join(map(str,values))+"))return 1;")
        src.append("return 42;}")
        self.execute("\n".join(src))
        asm=(self.path/'unit.s').read_text()
        self.assertNotIn('__k3_divmod',asm)
        self.assertIn('shri r5, #18',asm)
        self.assertIn('shri r5, #9',asm)

    def test_register_tail_across_nested_calls_and_overflow(self):
        self.execute("""
int next;
int step(void){ return ++next; }
int sum4(int a,int b,int c,int d){return 1000*a+100*b+10*c+d;}
int sum5(int a,int b,int c,int d,int e){return a+b+c+d+e;}
int check(int n){return n+41;}
int main(void){
 if(sum4(step(),step(),step(),step())!=1234) return 1;
 if(sum5(1,2,3,4,sum4(0,0,0,5))!=15) return 2;
 return check(1);
}""")
        asm=(self.path/'unit.s').read_text()
        self.assertIn('    li r1, #41',asm)
        self.assertNotIn('    ldi r0, #1\n    push r0\n    pop r0\n    push r6',asm)
    def test_enum_indexed_static_pointer_table(self):
        self.execute("""
enum slots { LOWER=1, UPPER=4 };
static const char * const labels[] = { [UPPER]="Z", [LOWER]="A", "B" };
int main(void){
 if(sizeof(labels)!=5 || labels[0] || labels[3])return 1;
 if(labels[LOWER][0]!='A' || labels[2][0]!='B')return 2;
 return labels[UPPER][0]-48;
}""")
    def test_short_circuit_nonunit_values_and_direct_conditions(self):
        self.execute("""
volatile int calls;
int bump(void){++calls;return -7;}
int main(void){
 volatile int v=4;
 if((v || bump())!=1 || calls) return 1;
 if((0 && bump())!=0 || calls) return 2;
 if((v && bump())!=1 || calls!=1) return 3;
 if((0 || bump())!=1 || calls!=2) return 4;
 if((-1<v)+(v>3)+(v<=4)+(v>=4)+(4==v)+(v!=0)!=6)return 5;
 do {v--;} while(v);
 return v ? 0 : 42;
}""",base=3812798743493)
    def test_branch_only_comparisons_and_nested_shortcuts(self):
        self.execute("""
volatile int seen;
int hit(int n){seen=seen*10+n;return n;}
int main(void){
 volatile unsigned hi=(unsigned)-1, lo=1;
 volatile int a=-3812798742493,b=3812798742493;
 if(!(hi>lo && lo<hi) || hi<=lo || lo>=hi)return 1;
 if(!(a<b && b>a && b>=b && a<=a) || a==b || b!=b)return 2;
 if((hi<lo && hit(1)) || !(hit(2) || hit(3)))return 3;
 if(!(lo==1 && (hit(4) && hi!=0)) || seen!=24)return 4;
 int i=0;
 do {i++;} while(i<2 || (i!=3 && hit(5)));
 for(;i<=5 && hi>lo;i++){}
 while(i>3 && !(hi==lo))i--;
 if(i!=3 || seen!=245)return 5;
 return (hi>=lo && a!=0 ? (hit(6) ?: 9) : 0)*7;
}""",base=3812798743493)

    def test_four_trit_local_and_literal_boundaries(self):
        code="""
int main(void){
 int pad[39]; int near=40; int far=41;
 pad[0]=near; pad[38]=far;
 return pad[0]+pad[38]-39;
}"""
        self.execute(code)
        asm=(self.path/'unit.s').read_text().splitlines()
        for load in ('ldi r1, #-40','li r1, #-41','ldi r0, #40','li r0, #41'):
            self.assertIn('    '+load,asm)
    def test_empty_record_arguments_preserve_addresses_and_evaluation(self):
        self.execute("""
struct empty {};
struct outer {int first;struct empty field;int last;};
struct outer o={.first=9,.last=33};
int hits;
struct outer *touch(void){ hits++; return &o; }
int check(struct empty a,int b,int c,int d,struct empty e,int tail){
 if(sizeof(a) || sizeof(e) || &a==&e || &e==&o.field || &a==&o.field)return -1;
 return hits==2 && c==3 && d==4 ? b+tail : -2;
}
int main(void){
 return check(touch()->field,o.first,3,4,touch()->field,o.last);
}""")
    def test_incomplete_table_typedef_per_object_and_parameter(self):
        self.execute("""
struct token {int key; const char *label;};
typedef struct token Table[];
static const Table a={{1,"a"},{2,"b"}};
static const Table b={{10,"c"}};
int read(const Table table){return table[0].key;}
int main(void){
 Table c={{30,"d"},{3,"e"},{4,"f"}};
 if(sizeof(a)!=4 || sizeof(b)!=2 || sizeof(c)!=6)return -1;
 if(a[1].label[0]!='b')return -2;
 return read(b)+read(c)+a[1].key;
}""")
    def test_inferred_local_array_bounds(self):
        self.execute("""
int main(void){
 const char *names[]={"BOOT_IMAGE=", "kexec", (void *)0};
 int values[]={11,(2+3),23,};
 char key[]="abc";
 if(sizeof(names)!=3 || names[2] || names[1][0]!='k')return -1;
 return values[0]+values[1]+values[2]+sizeof(key)-1;
}""")
        for decl in ('int a[];', 'int a[]={};', 'int a[]={[2]=1};'):
            src=self.path/'invalid.c'
            src.write_text('int main(void){'+decl+'return 0;}')
            self.assertNotEqual(self.run_tool([CC,str(src),'-o',str(self.path/'bad.s')]).returncode,0)
    def test_statement_fragments_retire_between_functions(self):
        source='static inline __attribute__((always_inline)) int inc(int i){return ({i+1;});}\n'
        for i in range(36):
            source+=f'int fn{i}(int i){{'+ 'i=({i+1;});'*30 +'return inc(i); }\n'
        self.execute(source+'int main(void){return inc(fn35(10));}',base=1000000)

    def test_unsized_parameter_arrays(self):
        self.execute("""
int sum(int a[][2]) { return a[0][0]+a[1][1]; }
int main(void) {
    int a[2][2]={{10,0},{0,11}};
    int (*f)(int a[][2])=sum;
    return sum(a)+f(a);
}
""")
        for param in ('int a[2][]', 'void a[]'):
            unit=self.path/'invalid.c'
            unit.write_text(f'extern int bad({param});')
            self.assertNotEqual(self.run_tool([CC,str(unit),'-o',str(self.path/'bad.s')]).returncode,0)

    def test_many_external_declarations(self):
        self.execute(''.join(f'extern int ext{i};\n' for i in range(512))+
                     'int last=42; int main(void){return last;}')

    def test_runtime_offsetof_keeps_cell_stride_and_single_evaluation(self):
        self.execute("""
struct Node { int prefix; int data[3]; };
struct Tree { int meta; struct Node node[2]; };
_Static_assert(__builtin_offsetof(struct Tree,node[1].data[2])==8);
int from_node(int i, int j){
    int off=__builtin_offsetof(struct Tree,node[i++].data[j++]);
    return off==8 && i==2 && j==3;
}
int main(void){
    struct Tree tree;
    int i=1;
    int *member=&tree.node[i].data[2];
    if(member-__builtin_offsetof(struct Tree,node[i].data[2])!=(int *)&tree)return -1;
    return from_node(i,2) ? 42 : -2;
}
""")

    def test_direct_goto_function_scope_and_inline_relabeling(self):
        self.execute("""
static inline __attribute__((always_inline)) int select(int n){
    if(n<0)goto fail;
    return n;
fail:
    return 21;
}
int twice(int n){
    int count=0;
again:
    { if(++count<2)goto again; }
    if(count==2)goto done;
    return -1;
done:
    return select(n)+select(-1);
}
int main(void){goto fail;return -1;fail:return twice(21);}
""")
    def test_object_size_uses_cell_extents_and_unevaluated_operands(self):
        self.execute("""
struct Packet { int first; char name[7]; int tail[2]; };
int check(char *p){
    return __builtin_object_size(p,0)==7625597484986UL && __builtin_object_size(p,3)==0;
}
int main(void){
    struct Packet x;
    struct Packet arr[3];
    int i=0;
    if(__builtin_object_size(&x,0)!=10 || __builtin_object_size(x.name,0)!=9)return -1;
    if(__builtin_object_size(&x.name[2],1)!=5 || __builtin_object_size(x.name+7,3)!=0)return -2;
    if(__builtin_object_size("abc",2)!=4 || __builtin_object_size(arr+1,2)!=20)return -3;
    if(__builtin_object_size(&arr[1].tail[1],0)!=11)return -4;
    if(__builtin_object_size(x.name+i++,0)!=7625597484986UL || i!=0)return -5;
    if(!check(x.name))return -6;
    return 42;
}
""")
    def test_dynamic_offsetof_checks_each_dimension(self):
        c=self.path/'index.c';assembly=self.path/'index.s';image=self.path/'index.k3b'
        for i,j in [('-1','0'),('2','0'),('0','3'),('0','7625597484986UL')]:
            with self.subTest(i=i,j=j):
                c.write_text('struct N{int data[3];};struct T{struct N node[2];};'
                             'int offset(int i,unsigned long j){return __builtin_offsetof(struct T,node[i].data[j]);}'
                             'int main(void){return offset('+i+','+j+');}')
                for cmd in ([CC,c,'-o',assembly],[ASM,assembly,'-o',image]):
                    result=self.run_tool(cmd)
                    self.assertEqual(result.returncode,0,result.stderr)
                result=self.run_tool([VM,'-d','-s','2000000',image])
                self.assertNotEqual(result.returncode,0)
                self.assertIn('status=trapped',result.stdout+result.stderr)

    def test_cold_variadic_body_uses_the_native_call_frame(self):
        self.execute("""
__attribute__((format(printf,1,2))) int cold_value(const char *fmt,...) __attribute__((cold));
int cold_value(const char *fmt,...){
    __builtin_va_list ap;
    __builtin_va_start(ap,fmt);
    int n=__builtin_va_arg(ap,int);
    __builtin_va_end(ap);
    return n;
}
int main(void){return cold_value("%d",42);}
""")

    def test_case_ranges_cover_balanced_and_natural_cuts(self):
        self.execute("""
int level(char ch){switch(ch){case '0' ... '7':case 'c':return 1;}return 0;}
int balanced(int x){switch(x){case -3812798742493 ... -1:return 2;default:return 3;}}
int natural(unsigned x){switch(x){case 3812798742492U ... 3812798742495U:return 4;
case 7625597484985U ... 7625597484986U:return 5;default:return 6;}}
int main(void){
 if(!level('0') || !level('7') || !level('c') || level('8'))return -1;
 if(balanced(-3812798742493)!=2 || balanced(-1)!=2 || balanced(0)!=3)return -2;
 if(natural(3812798742491U)!=6 || natural(3812798742492U)!=4 ||
    natural(3812798742493U)!=4 || natural(3812798742494U)!=4 ||
    natural(3812798742495U)!=4 || natural(3812798742496U)!=6 ||
    natural(7625597484986U)!=5 || natural(0)!=6)return -3;
 return 42;}
""")
        for labels in ['case 1 ... 3:case 3:', 'case 5 ... 4:',
                       'case -1:case 7625597484985U ... 7625597484986U:']:
            unit=self.path/'range.c';out=unit.with_suffix('.s')
            unit.write_text('void test(unsigned n){switch(n){'+labels+'break;}}')
            out.write_text('preserved')
            result=self.run_tool([CC,str(unit),'-o',str(out)])
            self.assertNotEqual(result.returncode,0)
            self.assertIn('range',result.stderr)
            self.assertEqual(out.read_text(),'preserved')

    def test_void_and_multilevel_pointer_calls(self):
        self.execute('''typedef int *P;typedef P *PP;
int state;
void set(PP p,int value){**p=value;return;}
void **identity(void **p){return p;}
void tick(void){state++;}
int main(void){int value=40;P p=&value;PP q=&p;
 set(q,41);void *v=p;void **vv=&v;
 if(identity(vv)!=vv)return -1;
 tick();(void)tick();
 if(sizeof(void **)!=1 || sizeof(PP)!=1)return -2;
 return **q+state-1;}
''')
    def test_struct_pointer_chains_and_single_element_fields(self):
        self.execute('''struct Node{int value;int cells[1];struct Node *next;};
int read(const struct Node *p){return p->next->value+p->cells[0];}
int main(void){struct Node a,b;struct Node *p=&a;
 a.value=1;b.value=20;a.next=&b;p->cells[0]=22;
 if(sizeof(a)!=3 || sizeof(p->cells)!=1)return -1;
 p->next->value+=1;p->cells[0]--;
 return read(p);}
''')
    def test_arrays_and_unevaluated_sizeof(self):
        self.execute('''typedef int Row[3];
int main(void){Row rows[2];int n=1;int *p=&rows[0][0];
 rows[1][2]=40;
 if(sizeof(rows)!=6 || sizeof(rows[0])!=3 || sizeof(*p)!=1)return -1;
 if(sizeof(n++)!=1 || n!=1)return -2;
 return rows[1][2]+sizeof(rows[1][2])+n;}
''')
    def test_qualifiers_at_each_pointer_level(self):
        self.execute('''typedef int *P;
int main(void){int n=40;const P fixed=&n;*fixed=41;
 const int *read=fixed;const int *const both=read;
 volatile int marker=1;
 if(sizeof(both)!=1)return -1;
 if(read-fixed!=0 || fixed-read!=0)return -2;
 return *both+marker;}
''')
    def test_logical_pointer_order_and_native_steps(self):
        self.execute('''int main(void){int *p=(int *)3812798742493;
 int *q=p+1;
 if(q<=p || p>=q || q-p!=1 || p-q!=-1)return -1;
 if((int)q!=-3812798742493)return -2;
 if((int)p++!=3812798742493 || p!=q)return -3;
 --p;p+=1;p-=1;
 if(p!=q-1 || 1+p!=q)return -4;
 return 42;}
''')
    def test_struct_pointer_steps_use_object_word_size(self):
        self.execute('''struct Entry{int a;int b[2];};
int main(void){struct Entry entries[3];struct Entry *p=&entries[0];
 p++;p->a=40;(p+1)->b[1]=2;
 if(p-entries!=1 || &entries[2]-p!=1)return -1;
 return entries[1].a+entries[2].b[1];}
''')
    def test_const_void_and_signature_rejections_preserve_output(self):
        cases={
          'range_down':'int a[4]={[2 ... 0]=3};',
          'range_end':'int a[4]={[2 ... 4]=3};',
          'range_local':'int f(void){int a[3]={[0 ... 2]=3};return a[0];}',
          'frame_deep':'void *f(void){return __builtin_frame_address(1);}',
          'frame_dynamic':'void *f(int x){return __builtin_frame_address(x);}',
          'return_deep':'void *f(void){return __builtin_return_address(1);}',
          'return_dynamic':'void *f(int x){return __builtin_return_address(x);}',
          'jump_unknown':'int f(void){goto missing;}',
          'jump_duplicate':'int f(void){a:;a:return 0;}',
          'jump_cleanup':'void end(int *p){} int f(void){goto exit;int i __attribute__((cleanup(end)))=1;exit:return i;}',
          'jump_cleanup_out':'void end(int *p){} int f(void){{int i __attribute__((cleanup(end)))=1;goto exit;}exit:return 1;}',
          'jump_cleanup_sibling':'void end(int *p){} int f(void){{int i __attribute__((cleanup(end)))=1;goto exit;}{int j __attribute__((cleanup(end)))=1;exit:return j;}}',
          'jump_cleanup_back':'void end(int *p){} int f(void){again:;int i __attribute__((cleanup(end)))=1;goto again;}',
          'jump_expression':'int f(void){int i=({goto exit;1;});exit:return i;}',
          'size_mode':'int f(int i){return __builtin_object_size(&i,i);}',
          'size_bad_mode':'int f(int i){return __builtin_object_size(&i,4);}',
          'size_nonpointer':'int f(int i){return __builtin_object_size(i,0);}',
          'offset_past_end':'struct S{int a[2];};int main(){return __builtin_offsetof(struct S,a[2]);}',
          'offset_pointer':'struct S{int a[2];};int main(){int *p;return __builtin_offsetof(struct S,a[p]);}',
          'const_scalar':'int main(){const int x=1;x=2;return x;}',
          'const_pointer_target':'int main(){int x=1;const int *p=&x;*p=2;return x;}',
          'const_array':'int main(){const int x[1]={1};x[0]++;return x[0];}',
          'const_array_typedef':'typedef int A[1];int main(){const A x={1};x[0]=2;return x[0];}',
          'const_pointer_object':'int main(){int x=1;int *const p=&x;p++;return x;}',
          'const_struct_member':'struct S{int x;};int main(){struct S s;const struct S *p=&s;p->x=2;return 0;}',
          'qualifier_drop':'int main(){const int x=1;const int *p=&x;int *q=p;return *q;}',
          'deep_qualification':'int main(){int *p=0;const int **q=&p;return 0;}',
          'void_object':'int main(){void x;return 0;}',
          'void_deref':'int main(){void *p=0;return *p;}',
          'void_value':'void f(void){}int main(){return f();}',
          'conflicting_union':'struct A{union{int a;int b;};};struct A t={.a=1,.b=2};int main(){return 0;}',
          'nested_tail':'struct A{int x;int a[];};struct B{struct A b;};struct B b={{1,{2}}};int main(){return 0;}',
          'local_tail':'struct A{int x;int a[];};int main(){struct A a={1,{2}};return 0;}',
          'function_alias_conflict':'typedef int F(int);F f,g;int g(int *x){return *x;}int main(){return 0;}',
          'nested_unbounded_alias':'typedef int A[];typedef A Bad[2];int main(){return 0;}',
          'unbounded_alias_const':'typedef int A[];const A a={1};int main(){a[0]=3;return 0;}',
          'unbounded_alias_local':'typedef int A[];int main(){A a;return 0;}',
          'inferred_sparse':'int a[]={[5]=1};int main(){return 0;}',
          'inferred_empty':'int a[]={};int main(){return 0;}',
          'static_record_mismatch':'struct A{int a;};struct B{int a;};struct A a=(struct B){42};int main(){return 0;}',
          'unsupported_object_alignment':'int a __attribute__((aligned(2)));int main(){return 0;}',
          'void_condition':'void f(void){}int main(){if(f())return 1;return 0;}',
          'void_switch':'void f(void){}int main(){switch(f()){default:return 1;}return 0;}',
          'void_return':'void f(void){return 1;}int main(){f();return 0;}',
          'missing_return':'int f(void){return;}int main(){return f();}',
          'void_arithmetic':'int main(){void *p=0;p++;return 0;}',
          'unevaluated_void_arithmetic':'int main(){void *p=0;return sizeof(++p);}',
          'pointer_compound_pointer':'int main(){int *p=0;p-=p;return 0;}',
          'signature_result':'int *f(void);int f(void){return 1;}int main(){return 0;}',
          'signature_argument':'int f(int *p);int f(int **p){return 0;}int main(){return 0;}',
          'call_qualification':'int f(int *p){return *p;}int main(){const int x=1;return f(&x);}',
          'pointer_plus_pointer':'int main(){int *p=0;return (int)(p+p);}',
          'callback_arguments':'typedef int (*F)(int);int main(){F f=0;return f();}',
          'callback_signature':'typedef int (*F)(int);int wrong(int *p){return *p;}int main(){F f=wrong;return 0;}',
          'callback_string_initializer':'typedef int (*F)(int);F bad="not code";int main(){return 0;}',
          'global_qualification':'const int value=42;int *bad=&value;int main(){return 0;}',
          'function_assignment':'int f(void){return 1;}int main(){*(&f)=1;return 0;}',
          'array_return_type':'typedef int A[2];A bad(void){return 0;}int main(){return 0;}',
          'typedef_namespace':'int value;typedef int value;int main(){return 0;}',
        }
        for name,source in cases.items():
            with self.subTest(case=name):
                c=self.path/'bad.c';assembly=self.path/'protected.s'
                c.write_text(source);assembly.write_text('preserved output\n')
                completed=self.run_tool([CC,str(c),'-o',str(assembly)])
                self.assertNotEqual(completed.returncode,0,(name,completed.stdout))
                self.assertIn('error:',completed.stderr)
                self.assertEqual(assembly.read_text(),'preserved output\n')
                self.assertEqual(completed.stdout,'')
    def test_function_pointers_callbacks_and_fifth_stack_argument(self):
        source='''typedef int (*Unary)(int);
typedef int (*Five)(int,int,int,int,int);
struct Ops{Unary transform;};
int plus(int x){return x+1;}
int add5(int a,int b,int c,int d,int e){return a+b+c+d+e;}
int apply(Unary fn,int value){return fn(value);}
int main(void){Unary f=&plus;Unary table[2];Five five=add5;struct Ops ops;
 table[0]=plus;table[1]=f;ops.transform=f;
 if(apply(f,40)!=41 || (*f)(40)!=41)return -1;
 if(table[0](40)!=41 || ops.transform(40)!=41)return -2;
 if(five(plus(0),2,3,4,32)!=42)return -3;
 if(sizeof(int (*)(int))!=1)return -4;
 return ((int (*)(int))f)(41);
}
'''
        for base in (10000,(3**27-1)//2-100):
            with self.subTest(base=base): self.execute(source,base=base)
    def test_extended_stack_arguments_direct_indirect_and_recursive(self):
        for count in (6,8,16):
            parameters=','.join(f'int a{i}' for i in range(count))
            signature=','.join('int' for _ in range(count))
            expression='+'.join(f'{i+1}*a{i}' for i in range(count))
            recursion=','.join(['a0-1']+[f'a{i}' for i in range(1,count)])
            arguments=','.join(f'mark({i+1})' for i in range(count))
            expected=sum((i+1)**2 for i in range(count))
            order=0
            for i in range(count):order=order*3+i+1
            source=f'''typedef int (*F)({signature});
int order;
int mark(int n){{order=order*3+n;return n;}}
int combine({parameters}){{
 if(a0>0 && a1==0)return combine({recursion})+1;
 return {expression};
}}
int main(void){{F f=combine;
 if(combine({arguments})!={expected} || order!={order})return -1;
 order=0;
 if(f({arguments})!={expected} || order!={order})return -2;
 return 42;
}}
'''
            # Separate recursion case changes the second argument to select
            # the recursive path while preserving all later stack arguments.
            recursive_values=['2','0']+[str(i+1) for i in range(2,count)]
            recursive_expected=sum((i+1)**2 for i in range(2,count))+2
            source=source.replace('return 42;',f'if(f({",".join(recursive_values)})!={recursive_expected})return -3;return 42;')
            for base in (10000,(3**27-1)//2-80):
                with self.subTest(count=count,base=base):self.execute(source,base=base)
    def test_character_and_boolean_stack_arguments(self):
        self.execute('''typedef int (*F)(int,int,int,int,char,unsigned char,_Bool,int);
int values(int a,int b,int c,int d,char fifth,unsigned char sixth,_Bool seventh,int eighth){
 if(a!=1 || b!=2 || c!=3 || d!=4 || fifth!=-9841 || sixth!=19682 || seventh!=1)return -1;
 return eighth;
}
int main(void){F f=values;return f(1,2,3,4,9842,-1,-10,42);}
''')
    def test_first_anonymous_union_member_and_following_field(self):
        self.execute('''struct Node {int prev;union {unsigned int flags;struct {int n;} atomic;};int next;};
struct Node a={1,3,5};
struct Node b={.flags=9,.next=11};
int main(void){
 struct Node c={.prev=13,.flags=3,7};
 if(c.next!=7 || a.next!=5 || b.prev!=0)return -1;
 return a.atomic.n+a.next+b.flags+b.next+c.prev+1;}''')

    def test_braced_record_arrays_and_flexible_relocations(self):
        self.execute("""struct Id {int nr; int *ns;};
struct P {int n; struct Id numbers[];};
int space=17;
struct P init={.n=2,.numbers={{.nr=1,.ns=&space},{.nr=4,.ns=&space},}};
struct Id other[]={{3,&space},{5,&space}};
int guard=9;
int main(void){
 if(sizeof(init)!=1 || sizeof(other)!=4 || guard!=9)return -1;
 return *init.numbers[1].ns+init.numbers[1].nr+*other[0].ns+other[1].nr-init.numbers[0].nr;}""")
        c=self.path/'bad.c'
        c.write_text('struct Pair {int x,y;}; struct Pair a[]={1,2};')
        bad=self.run_tool([CC,str(c),'-o',str(self.path/'bad.s')])
        self.assertNotEqual(bad.returncode,0)
        self.assertIn('braces around each element',bad.stderr)

    def test_static_flexible_tail_is_per_definition(self):
        self.execute('''struct A {int n;int values[];};
struct A a={.n=2,.values={10,12}};
struct A b={1,{20}};
int guard=99;
int main(void){
 if(sizeof(a)!=1 || sizeof(b)!=1 || guard!=99)return -1;
 return a.values[0]+a.values[a.n-1]+b.values[b.n-1];}''')

    def test_function_typedef_declares_prototypes_and_pointer(self):
        self.execute('''typedef int Action(int);
Action inc, *cb=inc, dec;
int main(void){return cb(20)+dec(22);}
int inc(int a){return a+1;}
int dec(int a){return a-1;}''')

    def test_static_scalar_array_extents(self):
        self.execute('''extern const char * const names[];
const char * const names[]={"abc", "de", "",};
static int data[]={{1}, 2, (3+4)};
static char text[]="a" "b";
int main(void){if(sizeof(names)!=3||sizeof(data)!=3||sizeof(text)!=3)return -1;
return names[1][1]-text[1]+data[2]+32;}''')

    def test_designated_static_record_extents(self):
        self.execute("""enum { LAST=6 };
int x=17;
static const struct { int n; int *ref; } table[]={
 [LAST]={.n=4,.ref=&x}, [1]={3,&x}, {18,&x}, [4]={0,0},
};
int main(void){
 if(sizeof(table)!=14 || table[0].n || table[3].ref || table[5].n)return -1;
 return table[LAST].n+table[1].n+table[2].n+*table[6].ref;}""")
        for entry in ('[6561]={1}', '[1]=1', '[2+1]={3}'):
            src=self.path/'bad.c'
            src.write_text('struct A {int n;}; struct A table[]={'+entry+'};')
            self.assertNotEqual(self.run_tool([CC,str(src),'-o',str(self.path/'bad.s')]).returncode,0)

    def test_grouped_static_record_literals(self):
        self.execute("""typedef struct {unsigned long bits[2];int *ns;} Set;
struct Cred {Set active;Set limit;};
int n=11;
Set first=(((Set){{7,8},&n}));
struct Cred root={.active=((Set){{1,2},&n}),.limit=((Set){{3,4},&n})};
int main(void){
 if(first.bits[1]!=8 || root.limit.bits[0]!=3)return -1;
 return first.bits[0]+root.active.bits[1]+*first.ns+*root.active.ns+*root.limit.ns;}""")
        c=self.path/'bad.c'
        for suffix,msg in [('((A){1};',"after static record literal"),
                           ('((B){1});','incompatible static record literal')]:
            c.write_text('typedef struct {int x;} A; typedef struct {int y;} B; A a='+suffix)
            result=self.run_tool([CC,str(c),'-o',str(self.path/'bad.s')])
            self.assertNotEqual(result.returncode,0)
            self.assertIn(msg,result.stderr)

    def test_static_nested_record_literal(self):
        self.execute('''typedef struct {int n;int *p;} Cell;
struct Lock {union {Cell rlock;};};
struct Head {struct Lock lock; Cell a[2];};
int n=20;
struct Head h __attribute__((__aligned__(1)))={
 .lock=(struct Lock){.rlock={.p=&n,.n=1}},
 .a={(Cell){.n=18},(Cell){.n=3}}};
Cell first=(Cell){.p=&h.a[0].n};
int main(void){return *h.lock.rlock.p+h.lock.rlock.n+*first.p+h.a[1].n;}''')

    def test_sectioned_enumerator_value_growth(self):
        unit=self.path/'values.c';out=self.path/'values.s'
        unit.write_text('enum Numbers{'+','.join('N%d'%i for i in range(2100))+
                        '};_Static_assert(N2099-N1==2098);')
        ok=self.run_tool([CC,'--no-startup','--sections',unit,'-o',out])
        self.assertEqual(ok.returncode,0,ok.stderr)
        bad=self.run_tool([CC,'--no-startup',unit,'-o',out])
        self.assertNotEqual(bad.returncode,0)
        self.assertIn('enumerator capacity exceeded',bad.stderr)

    def test_range_designators_preserve_relocations_and_cursor(self):
        self.execute("""
        int inc(int x){return x+1;}
        struct slot { int (*fn)(int); int depth; };
        struct slot table[6]={[1 ... 4]={.fn=inc,.depth=9},{inc,11}};
        int main(void){
            if(table[0].depth || table[5].depth!=11)return 0;
            int n=2;
            for(int i=1;i<5;i++)n+=table[i].fn(table[i].depth);
            return n;
        }""",base=(3**27-1)//2-100)

    def test_frame_address_exposes_saved_frame_and_link(self):
        self.execute("""
        int inner(void *frame, void *link, int a, int b, int c){
            void **fp=__builtin_frame_address(0);
            return fp[0]==frame && fp[1]==link ? a+b+c : 0;
        }
        int outer(void){
            return inner(__builtin_frame_address(0),__builtin_return_address(0),10,12,20);
        }
        int main(void){return outer();}
        """)
    def test_return_address_is_call_site_specific_and_restored(self):
        self.execute("""
        void *nested(void){return __builtin_return_address(0);}
        void *caller(void){
            void *before=__builtin_return_address(0);
            void *other=nested();
            if(before==other || before!=__builtin_return_address(0))return 0;
            return before;
        }
        int main(void){
            void *a=caller();void *b=caller();
            return a && b && a!=b ? 42 : 0;
        }""")
    def test_static_pointer_and_callback_array_initializers(self):
        self.execute('''typedef int (*Operation)(int);
static int plus(int n){return n+1;}
static int minus(int n){return n-1;}
int values[2]={20,22};int *view=values;
static Operation operations[2]={plus,&minus};
const char *names[2]={"left","right"};
int main(void){
 if(names[0][0]!=108 || names[1][0]!=114 || view!=values)return -1;
 return operations[0](view[0])+operations[1](view[1]);}
''',base=(3**27-1)//2-100)
    def test_division_remainder_sign_at_negative_code_addresses(self):
        source='''int main(void){
 if(109/9!=12 || 109%9!=1)return -1;
 if((-109)/9!=-12 || (-109)%9!=-1)return -2;
 if(109/(-9)!=-12 || 109%(-9)!=1)return -3;
 if((-109)/(-9)!=12 || (-109)%(-9)!=-1)return -4;
 char c=108;unsigned char u=-1;
 if(c!=108 || u!=19682)return -5;
 return 42;}
'''
        for base in (10000,(3**27-1)//2+1000):
            with self.subTest(base=base):self.execute(source,base=base)
    def test_full_range_division_against_integer_oracle(self):
        maximum=(3**27-1)//2
        pairs=[(109,9),(-109,9),(109,-9),(-109,-9),(maximum,1),
               (-maximum,1),(maximum,-maximum),(42,0),(0,0)]
        generator=random.Random(27)
        pairs += [(generator.randint(-maximum,maximum),generator.randint(-maximum,maximum))
                  for _ in range(48)]
        quotients=[];remainders=[]
        for a,b in pairs:
            q=0 if b==0 else (abs(a)//abs(b))*(-1 if (a<0)!=(b<0) else 1)
            quotients.append(q);remainders.append(0 if b==0 else a-q*b)
        columns={'a':[a for a,b in pairs],'b':[b for a,b in pairs],
                 'q':quotients,'r':remainders}
        source='\n'.join(f'int {name}[{len(pairs)}]={{{",".join(map(str,values))}}};'
                         for name,values in columns.items())+'''
int main(void){int i=0;while(i<'''+str(len(pairs))+'''){
 if(a[i]/b[i]!=q[i] || a[i]%b[i]!=r[i])return i+100;i++;}
 return 42;}
'''
        for base in (10000,maximum+1000):
            with self.subTest(base=base):self.execute(source,base=base)
    def test_native_character_and_boolean_conversions(self):
        values=[0,1,-1,9841,9842,-9841,-9842,19682,19683,-19683,
                3812798742493,-3812798742493]
        generator=random.Random(9)
        values += [generator.randint(-3812798742493,3812798742493) for _ in range(48)]
        unsigned=[x%19683 for x in values]
        signed=[x if x<=9841 else x-19683 for x in unsigned]
        columns={'inputs':values,'signed_values':signed,'unsigned_values':unsigned}
        source='\n'.join(f'int {name}[{len(values)}]={{{",".join(map(str,data))}}};'
                         for name,data in columns.items())+'''
char lower=-9842;unsigned char upper=-1;
char returned(int n){return n;}
int received(char n){return n;}
_Bool truth(int n){return n;}
int main(void){int i=0;
 if(lower!=9841 || upper!=19682)return -1;
 while(i<'''+str(len(values))+'''){
  char c=inputs[i];unsigned char u=inputs[i];
  if((int)c!=signed_values[i] || (int)u!=unsigned_values[i])return -2;
  if((int)(char)inputs[i]!=signed_values[i])return -3;
  if(returned(inputs[i])!=signed_values[i] || received(inputs[i])!=signed_values[i])return -4;
  if(truth(inputs[i])!=(inputs[i]!=0))return -5;
  i++;
 }
 char c=9841;
 if(c++!=9841 || c!=-9841)return -6;
 unsigned char u=19682;
 if(++u!=0 || --u!=19682)return -7;
 _Bool b=-1;if(b!=1)return -8;
 if(sizeof(char)!=1 || sizeof(unsigned char)!=1 || sizeof(_Bool)!=1)return -9;
 return 42;
}
'''
        self.execute(source)
    def test_native_string_code_units_and_escapes(self):
        self.execute(r'''int main(void){
 const char *text="a" "b\x63\0\f\v";
 if(sizeof("a" "b\x63\0\f\v")!=7)return -1;
 if(text[0]!=97 || text[2]!=99 || text[3]!=0)return -2;
 if(text[4]!=12 || text[5]!=11)return -3;
 if('\377'!=255 || '\x4ce2'!=-1)return -4;
 unsigned char *unit=(unsigned char *)"\x4ce2";
 if(unit[0]!=19682 || unit[1]!=0)return -5;
 if('\a'!=7 || '\b'!=8)return -6;
 return 42;
}
''')
    def test_native_long_and_extern_object_definitions(self):
        self.execute('''int value=40;extern int value;
signed long add(long int n){return n+2;}
int main(void){long x=value;
 if(sizeof(long)!=1 || sizeof(signed long)!=1)return -1;
 return add(x);}
''')
    def test_sizeof_function_call_does_not_execute_it(self):
        self.execute('''int calls;
int *address(void){calls++;return 0;}
int main(void){if(sizeof(address())!=1 || calls!=0)return -1;return 42;}
''')
    def test_gnu_omitted_conditional_evaluates_condition_once(self):
        source='''int calls;
int next(int value){calls++;return value;}
int main(void){
 int n=41;int value=n++ ?:99;
 if(value!=41 || n!=42)return -1;
 n=0;value=n++ ?:42;
 if(value!=42 || n!=1)return -2;
 if((next(0) ?:next(42))!=42 || calls!=2)return -3;
 if((next(42) ?:next(99))!=42 || calls!=3)return -4;
 unsigned long high=7625597484986UL;
 if((high ?:1UL)!=high)return -5;
 int cell=42;int *p=0;int *q=p ?: &cell;
 if(*q!=42)return -6;
 return 42;}
'''
        for base in (10000,(3**27-1)//2+1000):
            with self.subTest(base=base):self.execute(source,base=base)
    def test_forced_void_templates(self):
        self.execute("""
int total;
void bump(int x){total+=x;}
static inline __attribute__((__always_inline__)) void add(int *p,int a,int b,int c,int d,int e) {
  int n=a+b+c+d+e;
  *p+=n;
  bump(a);
}
static inline __attribute__((__always_inline__)) void touch(int x){}
int main(void){
 int n=0;int i=1;
 add(&n,i++,2,3,4,5);
 add(&n,i++,2,3,4,5);
 touch(i++);
 if(n!=31 || i!=4 || total!=3)return -1;
 return 42;
}
""")
        code=(self.path/'unit.s').read_text()
        self.assertNotIn('fn_add',code)
        self.assertNotIn('fn_touch',code)
        self.assertEqual(code.count('call fn_bump'),2)
        for body in ['f(x);','asm("nop");']:
            unit=self.path/'force.c'
            unit.write_text('static inline __attribute__((__always_inline__)) void f(int x){'+body+'}')
            result=self.run_tool([CC,str(unit),'-o',str(self.path/'force.s')])
            self.assertNotEqual(result.returncode,0)
            self.assertIn('forced inline',result.stderr)

    def test_native_function_name_storage(self):
        self.execute("""
const char *where(void){return __func__;}
static inline __attribute__((always_inline)) const char *inside(void){return __func__;}
int main(void){
 const char *p=where();
 if(p!=where() || p==__func__ || p[0]!='w' || p[4]!='e' || p[5])return -1;
 if(sizeof(__func__)!=5 || __func__[0]!='m' || __func__[4])return -2;
 if(inside()!=inside() || inside()[0]!='i' || inside()[6])return -3;
 return 42;
}
""")
        for source in ['const char *p=__func__;','void f(void){__func__[0]=1;}']:
            unit=self.path/'bad-name.c';unit.write_text(source)
            self.assertNotEqual(self.run_tool([CC,str(unit),'-o',str(self.path/'bad-name.s')]).returncode,0)

    def test_native_prediction_and_inline_loop_frames(self):
        self.execute("""
int seen;
void hot(void){seen+=2;}
void cold(void){seen+=1;}
static inline __attribute__((always_inline)) int count(int n){
 int sum=0;
 for(int i=0;i<n;i++){
  if(i==1)continue;
  if(i==4)break;
  sum+=i;
 }
 return sum;
}
int main(void){
 int i=0;
 if(__builtin_expect(i++,0))cold();else hot();
 if(__builtin_expect(i++,0))cold();
 if(__builtin_expect(123,1)!=123 || i!=2 || seen!=3)return -1;
 if(count(10)!=5 || count(3)!=2)return -2;
 return 42;
}
""")
        code=(self.path/'unit.s').read_text()
        self.assertLess(code.index('call fn_hot'),code.index('call fn_cold'))
        self.assertNotIn('fn_count',code)
        for expr in ['__builtin_expect(1,n)','__builtin_expect(1)','__builtin_expect(&n,0)']:
            unit=self.path/'expect.c'
            unit.write_text('int f(int n){return '+expr+';}')
            self.assertNotEqual(self.run_tool([CC,str(unit),'-o',str(self.path/'bad.s')]).returncode,0)

    def test_noinline_preserves_out_of_line_calls(self):
        self.execute("""
static inline __attribute__((__noinline__)) int next(int n){return n+1;}
__attribute__((noinline)) int call_next(int n){return next(n);}
int main(void){return call_next(41);}
""")
        asm=(self.path/'unit.s').read_text()
        for symbol in ('next','call_next'):
            self.assertIn('call fn_'+symbol,asm)
            self.assertIn('fn_'+symbol+':',asm)
        for bad in ('static inline __attribute__((noinline,always_inline)) int f(void){return 1;}',
                    'void f(void){int data __attribute__((noinline));}',
                    '__attribute__((noinline)) int data;',
                    'int __attribute((noinline)) data;',
                    'int __attribute((unknown_tag)) f(void);'):
            unit=self.path/'noinline.c';unit.write_text(bad)
            result=self.run_tool([CC,str(unit),'-o',str(self.path/'noinline.s')])
            self.assertNotEqual(result.returncode,0)
            self.assertIn('error:',result.stderr)

    def test_forced_inline_branches_and_results(self):
        source="""
int total;
static inline __attribute__((__always_inline__)) int f(void){return 1;}
static inline __attribute__((__always_inline__)) void stop(int x){return;}
static inline __attribute__((__always_inline__)) void show(int x){if(x)putc(x);}
static inline __attribute__((__always_inline__)) void add(int x){
 if(!x)return;
 total+=x;
}
static inline __attribute__((__always_inline__)) int twice(int x){
 add(x); if(!x)return f(); add(x); return total;
}
int main(void){
 int i=0;stop(i++);show(0);
 if(twice(0)!=1 || i!=1)return -1;
 if(twice(i++)!=2 || i!=2)return -2;
 return twice(20);
}
"""
        for base in (10000,(3**27-1)//2+1000):
            self.execute(source,base=base)
            code=(self.path/'unit.s').read_text()
            for name in ('f','stop','show','add','twice'):
                self.assertNotIn('fn_'+name,code)

    def test_global_pointer_qualifiers_do_not_spread_across_commas(self):
        self.execute('int *p,n;int main(void){p=&n;n=41;return *p+1;}')

    def test_pointer_predicate_is_unevaluated(self):
        self.execute("""
int state;
int *get(void){state++;return &state;}
int main(void){
 int a[3];int *p=a;
 _Static_assert(__builtin_k3_pointer_p(a),"array decay");
 _Static_assert(!__builtin_k3_pointer_p((unsigned long)p),"integer cast");
 if(!__builtin_k3_pointer_p(get()) || !__builtin_k3_pointer_p(p++))return -1;
 if(__builtin_k3_pointer_p(state++) || p!=a || state)return -2;
 return 42;
}
""")

    def test_static_inline_reachability(self):
        self.execute("""
extern int provider(void);
static inline int orphan(void){return provider();}
static inline int dead(void){return orphan();}
static inline int leaf(void){return 40;}
static int leaf(void) __attribute__((cold));
static inline int live(void){return leaf()+2;}
static inline int address(void){return live();}
int (*cb)(void)=address;
int main(void){return cb();}
""")
        code=(self.path/'unit.s').read_text()
        for name in ['provider','orphan','dead']:
            self.assertNotIn('fn_'+name,code)
        self.assertIn('fn_leaf:',code)
        unit=self.path/'bad.c'
        unit.write_text('static inline void unused(void){missing();} int main(void){return 42;}')
        result=self.run_tool([CC,str(unit),'-o',str(self.path/'bad.s')])
        self.assertNotEqual(result.returncode,0)
        self.assertIn('undeclared function',result.stderr)

    def test_unreachable_traps_on_entry(self):
        self.execute('int f(int n){if(n)return n;__builtin_unreachable();}int main(void){return f(42);}')
        c=self.path/'trap.c';assembly=self.path/'trap.s';image=self.path/'trap.k3b'
        c.write_text('int main(void){__builtin_unreachable();}')
        for cmd in ([CC,c,'-o',assembly],[ASM,assembly,'-o',image]):
            result=self.run_tool(cmd)
            self.assertEqual(result.returncode,0,result.stderr)
        result=self.run_tool([VM,'-d','-s','2000000',image])
        self.assertNotEqual(result.returncode,0)
        self.assertIn('status=trapped',result.stdout+result.stderr)
    def test_sectioned_enum_growth_preserves_forward_and_complete_tags(self):
        unit=self.path/'enums.c';output=self.path/'enums.s'
        body='enum Pending;enum First{FIRST=21};'+''.join(
            'enum Table%d{ITEM%d=%d};\n'%(i,i,i) for i in range(280))
        unit.write_text(body+'enum Pending{LAST=FIRST+ITEM21};_Static_assert(LAST==42);')
        args=[CC,'--no-startup','--sections',unit,'-o',output]
        result=self.run_tool(args)
        self.assertEqual(result.returncode,0,result.stderr)
        result=self.run_tool([CC,'--no-startup',unit,'-o',output])
        self.assertNotEqual(result.returncode,0)
        self.assertIn('enum tag capacity exceeded',result.stderr)
        unit.write_text(body+'enum First{BAD};')
        result=self.run_tool(args)
        self.assertNotEqual(result.returncode,0)
        self.assertIn('duplicate enum definition',result.stderr)

    def test_sectioned_alias_storage_preserves_early_types(self):
        unit=self.path/'aliases.c';output=self.path/'aliases.s'
        unit.write_text(''.join('typedef int Name%d;\n'%i for i in range(320))+
                        'Name0 f(Name319 value){return value;}')
        result=self.run_tool([CC,'--no-startup','--sections',unit,'-o',output])
        self.assertEqual(result.returncode,0,result.stderr)
        result=self.run_tool([CC,'--no-startup',unit,'-o',output])
        self.assertNotEqual(result.returncode,0)
        self.assertIn('too many typedefs',result.stderr)
    def test_parenthesized_percpu_function_typedef(self):
        self.execute("""typedef int (distance_t)(unsigned from, unsigned to);
typedef int (*dispatch_t)(distance_t, unsigned, unsigned);
int distance(unsigned a,unsigned b){return b-a;}
int invoke(distance_t fn,unsigned a,unsigned b){return fn(a,b);}
int main(void){dispatch_t call=invoke;return call(distance,9,51);}""")
    def test_indirect_record_snapshots_and_hidden_return(self):
        self.execute("""
struct Pair { int a, b; };
typedef struct Pair (*Fn)(int,struct Pair,int,int,struct Pair,int);
struct Pair build(int a,struct Pair b,int c,int d,struct Pair e,int f){
    int old=b.a; b.a=0; e.b=0;
    return (struct Pair){a+old+c, d+e.a+f};
}
struct Pair get(void){return (struct Pair){4,5};}
int visits;
Fn pick(void){ visits++; return build; }
int main(void){
    struct Pair (*source)(void)=get;
    struct Pair p=source();
    struct Pair q=pick()(1,p,p.a=10,2,p,15);
    if(visits!=1 || p.a!=10 || p.b!=5 || q.a!=15 || q.b!=27)return -1;
    return q.a+q.b;
}""")
        self.execute("""
struct Pair { int a,b; };
typedef void (*Visit)(struct Pair);
int result;
void add(struct Pair p){result=p.a+p.b;p.a=0;}
int main(void){Visit v=add;struct Pair p={17,25};v(p);if(p.a!=17)return -1;return result;}
""")

    def test_function_typedefs_and_static_inline_annotations(self):
        self.execute('''typedef int Operation(int);
typedef Operation *Callback;
struct Pair{int a;int b;};typedef void (*Consumer)(struct Pair);
typedef struct Pair (*Producer)(void);struct Hold{Consumer consume;Producer produce;};
static inline __attribute__((__gnu_inline__,__unused__,__no_instrument_function__))
int increment(int value){return value+1;}
int invoke(Callback callback,int value){return callback(value);}
int main(void){if(sizeof(struct Hold)!=2)return -1;return invoke(increment,41);}
''')
        for source,diagnostic in [
            ('extern inline int f(void){return 1;}', 'external inline linkage'),
            ('static inline __attribute__((__always_inline__)) int f(int x,...){return 1;}', 'unsupported static inline'),
            ('static inline int value;', 'inline requires a function'),
            ('struct Pair{int a;int b;};typedef struct Pair (*F)(void);F f;int main(void){f();return 0;}', 'aggregate function pointer calling convention'),
            ('struct Pair{int a;int b;};typedef void (*F)(struct Pair);F f;int main(void){struct Pair p;f(p);return 0;}', 'aggregate function pointer calling convention')]:
            unit=self.path/'inline-invalid.c';output=self.path/'inline-invalid.s'
            unit.write_text(source);output.write_text('preserve')
            result=self.run_tool([CC,str(unit),'-o',str(output)])
            self.assertNotEqual(result.returncode,0)
            self.assertIn(diagnostic,result.stderr)
            self.assertEqual(output.read_text(),'preserve')
    def test_static_assertions_check_native_constants_in_all_scopes(self):
        self.execute('''_Static_assert(sizeof(int)==1,"native word");
struct Layout{_Static_assert(sizeof(void *)==1);int value;};
int main(void){_Static_assert(sizeof(struct Layout)==1,"layout");
int x=({ _Static_assert((unsigned long)-1==7625597484986UL,"native range");42;});return x;}
''')
        for source,message in [
            ('_Static_assert(0,"must fail");int main(void){return 42;}', 'static assertion failed: must fail'),
            ('int main(void){int x=1;_Static_assert(x,"nonconstant");return 42;}', 'constant integer'),
            ('int main(void){if(0){_Static_assert(0,"unreachable");}return 42;}', 'static assertion failed'),
            ('_Static_assert(1,L"wide");int main(void){return 42;}', 'ordinary string literal'),
            ('_Static_assert(1,"ordinary" L"wide");int main(void){return 42;}', 'ordinary string literal'),
            ('_Static_assert(0,"joined " "message");int main(void){return 42;}', 'static assertion failed: joined message')]:
            unit=self.path/'assert-invalid.c';output=self.path/'assert-invalid.s'
            unit.write_text(source);output.write_text('preserve')
            result=self.run_tool([CC,str(unit),'-o',str(output)])
            self.assertNotEqual(result.returncode,0)
            self.assertIn(message,result.stderr)
            self.assertEqual(output.read_text(),'preserve')
    def test_native_integer_bounds_and_nominal_type_queries(self):
        self.execute('''typedef unsigned long Count;
_Static_assert(__builtin_types_compatible_p(const int,int),"top-level qualifiers");
_Static_assert(!__builtin_types_compatible_p(const int *,int *),"pointed-to qualifiers");
_Static_assert(!__builtin_types_compatible_p(int,long),"native ranks remain distinct");
_Static_assert(__builtin_types_compatible_p(Count,unsigned long),"typedef identity");
_Static_assert(__builtin_types_compatible_p(int[3],int[3]),"array identity");
_Static_assert(!__builtin_types_compatible_p(int[3],int[4]),"array extent");
int main(void){if(__builtin_k3_type_max(unsigned long)!=7625597484986UL || __builtin_k3_type_min(long)!=-3812798742493)return -1;
if(__builtin_k3_type_max(unsigned char)!=19682 || __builtin_k3_type_min(signed char)!=-9841)return -2;
if(__builtin_k3_type_max(unsigned short)!=387420488 || __builtin_k3_type_min(short)!=-193710244)return -3;
if(__builtin_k3_type_max(_Bool)!=1 || __builtin_k3_type_min(_Bool)!=0)return -4;return 42;}
''')
        for source in ['struct X{int x;};int main(void){return __builtin_k3_type_max(struct X);}',
                       'int main(void){return __builtin_k3_type_min(void *);}']:
            unit=self.path/'bounds-invalid.c';output=self.path/'bounds-invalid.s'
            unit.write_text(source);output.write_text('preserve')
            result=self.run_tool([CC,str(unit),'-o',str(output)])
            self.assertNotEqual(result.returncode,0)
            self.assertIn('integer type',result.stderr)
            self.assertEqual(output.read_text(),'preserve')
    def test_opaque_external_objects_require_layout_only_at_use(self):
        self.execute("""struct Opaque;extern struct Opaque remote;
struct Opaque *address(void){return &remote;}
struct Opaque{int value;};struct Opaque remote;
int main(void){remote.value=42;if(sizeof(remote)!=1)return -1;return address()->value;}
""")
        for source in [
            'struct Opaque;extern struct Opaque remote;int main(void){return sizeof(remote);}',
            'struct Opaque;struct Opaque remote;int main(void){return 42;}',
            'struct Opaque;extern struct Opaque remote;int main(void){return remote.value;}',
            'extern int array[];int main(void){return 42;}']:
            unit=self.path/'opaque-invalid.c';out=self.path/'opaque-invalid.s';unit.write_text(source);out.write_text('preserve')
            result=self.run_tool([CC,str(unit),'-o',str(out)])
            self.assertNotEqual(result.returncode,0);self.assertEqual(out.read_text(),'preserve')

    def test_promoted_flexible_array_in_union(self):
        self.execute("""
struct Range { int start, end; };
struct Map { int count; union { struct Range first;
    struct { struct {} empty; struct Range ranges[]; }; }; };
int storage[5];
int main(void) {
    struct Map *map=(struct Map *)storage;
    if(sizeof(struct Map)!=3 || __builtin_offsetof(struct Map,ranges)!=1)return -1;
    map->first.start=17;
    map->ranges[1].end=25;
    return map->ranges[0].start+storage[4];
}
""")
    def test_alternate_flexible_views_of_last_union(self):
        self.execute("""
struct Pair { int first, last; };
struct Program { int count; union {
    struct { struct {} marker_a; struct Pair pairs[]; };
    struct { struct {} marker_b; int cells[]; };
}; };
int storage[5];
int main(void) {
    struct Program *p=(struct Program *)storage;
    if(sizeof(struct Program)!=1 || __builtin_offsetof(struct Program,pairs)!=1 ||
       __builtin_offsetof(struct Program,cells)!=1)return -1;
    p->pairs[1].last=19;
    p->cells[0]=23;
    return p->cells[3]+p->pairs[0].first;
}
""")
    def test_constant_offsetof_flexible_member(self):
        header = "struct Pair{int a,b;};struct Tail{int n;struct Pair data[];};"
        self.execute(header + """
_Static_assert(__builtin_offsetof(struct Tail,data[0])==1);
_Static_assert(__builtin_offsetof(struct Tail,data[1].b)==4);
_Static_assert(__builtin_offsetof(struct Tail,data[3812798742492L].b)==7625597484986UL);
int main(void){return 42;}
""")
        for sub in ['-1', 'i', '3812798742493L', '7625597484986UL']:
            unit=self.path/'tail-offset.c'
            unit.write_text(header+'int f(int i){return __builtin_offsetof(struct Tail,data['+sub+'].b);}')
            result=self.run_tool([CC,str(unit),'-o',str(self.path/'tail-offset.s')])
            self.assertNotEqual(result.returncode,0)
            self.assertIn('offsetof',result.stderr)

    def test_flexible_array_layout_and_backed_tail_access(self):
        self.execute('''struct Tail{int count;int values[];};
int cells[4];int main(void){struct Tail *tail=(struct Tail *)cells;
if(sizeof(struct Tail)!=1 || __builtin_offsetof(struct Tail,values)!=1)return -1;
tail->count=3;tail->values[0]=40;tail->values[1]=41;tail->values[2]=42;
if(cells[0]!=3 || cells[1]!=40 || cells[2]!=41 || cells[3]!=42)return -2;return 42;}
''')
        for source in [
            'struct Bad{union{int x;struct{struct{} e;int data[];};};int after;};int main(void){return 42;}',
            'struct Bad{union{struct{int a;int x[];};struct{int b;int y[];};};int after;};int main(void){return 42;}',
            'struct Bad{int a;int x[],y;};int main(void){return 42;}',
            'struct Bad{int data[];};int main(void){return 42;}',
            'struct Bad{int count;int data[];int after;};int main(void){return 42;}',
            'union Bad{int count;int data[];};int main(void){return 42;}',
            'struct Tail{int count;int data[];};int main(void){struct Tail x;return sizeof(x.data);}',
            'int data[];int main(void){return 42;}',
            'struct Bad{int count;int data[3][];};int main(void){return 42;}']:
            unit=self.path/'flex-invalid.c';out=self.path/'flex-invalid.s'
            unit.write_text(source);out.write_text('preserve')
            result=self.run_tool([CC,str(unit),'-o',str(out)])
            self.assertNotEqual(result.returncode,0)
            self.assertEqual(out.read_text(),'preserve')
    def test_extended_aggregate_field_capacity_remains_bounded(self):
        fields=''.join('int field'+str(i)+';' for i in range(128))
        self.execute('struct Large{'+fields+'};int main(void){struct Large x;x.field127=42;'
            'if(sizeof(x)!=128 || __builtin_offsetof(struct Large,field127)!=127)return -1;return x.field127;}')
        unit=self.path/'too-many-fields.c';out=self.path/'too-many-fields.s'
        unit.write_text('struct Large{'+fields+'int extra;};int main(void){return 42;}');out.write_text('preserve')
        result=self.run_tool([CC,str(unit),'-o',str(out)])
        self.assertNotEqual(result.returncode,0)
        self.assertIn('too many aggregate fields',result.stderr)
        self.assertEqual(out.read_text(),'preserve')
    def test_generic_selection_keeps_type_and_effects(self):
        self.execute("""
        struct A{int value;};struct B{int value;};
        static inline __attribute__((always_inline)) int get(const struct A *p){return p->value;}
        static inline __attribute__((always_inline)) int other(const struct B *p){return 1;}
        int main(void){
            struct A a={40};const struct A *p=&a;int once=0;int data[2];
            int x=_Generic(*p,struct A:get,struct B:other)(p);
            _Generic(once++,default:once,int:data[0])=1;
            int n=_Generic(data,default:once++,int *:data[0]);
            return x+n+_Generic(p,const struct A *:1,default:0)+once;
        }""")
    def test_invalid_generic_associations(self):
        for expr in ['int:1,int:2','long:1','default:1,default:2','void:1,default:2','int:1,default:missing']:
            unit=self.path/'generic.c'
            unit.write_text('int main(void){return _Generic(1,'+expr+');}')
            self.assertNotEqual(self.run_tool([CC,str(unit),'-o',str(self.path/'g.s')]).returncode,0)
    def test_sectioned_prototypes_survive_table_growth(self):
        unit=self.path/'symbols.c';out=self.path/'symbols.s'
        prefix='struct first;int early(int x);'+''.join(f'int f{i}(void);' for i in range(1200))
        prefix+=''.join(f'struct tag{i}{{int x;}};' for i in range(320))
        prefix+='struct first{struct tag319 late;};_Static_assert(sizeof(struct first)==1);'
        unit.write_text(prefix+'int late(void){return early(42);}int early(int x){return x;}')
        cmd=[CC,'--no-startup','--sections',str(unit),'-o',str(out)]
        result=self.run_tool(cmd)
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertIn('call fn_early',out.read_text())
        unit.write_text(prefix+'int early(int *p);')
        out.write_text('preserve')
        result=self.run_tool(cmd)
        self.assertNotEqual(result.returncode,0)
        self.assertIn('conflicting declaration',result.stderr)
        self.assertEqual(out.read_text(),'preserve')
    def test_sectioned_aggregate_field_pool(self):
        fields=''.join(f'int field{i};' for i in range(192))
        unit=self.path/'layout.c';out=self.path/'layout.s'
        unit.write_text('struct T{int head;struct {'+fields+'};int tail;};'
                        '_Static_assert(sizeof(struct T)==194);'
                        '_Static_assert(__builtin_offsetof(struct T,field191)==192);'
                        'int f(struct T *p){return p->tail;}')
        cmd=[CC,'--no-startup','--sections',str(unit),'-o',str(out)]
        result=self.run_tool(cmd)
        self.assertEqual(result.returncode,0,result.stderr)
        unit.write_text('struct T{'+fields+'int field129;};')
        out.write_text('preserve')
        result=self.run_tool(cmd)
        self.assertNotEqual(result.returncode,0)
        self.assertIn('duplicate aggregate field',result.stderr)
        self.assertEqual(out.read_text(),'preserve')
    def test_declaration_window_keeps_symbols_and_stages_failures(self):
        # Multiple windows, with a function spanning the first boundary.
        prefix = 'typedef int value; int answer(void){return 42;}\n'
        prefix += 'int answer(void);\n'*10915
        prefix += 'int middle(void){value v=answer();'+('v=v+0;'*20)+'return v;}\n'
        prefix += 'int middle(void);\n'*11000
        self.execute(prefix+'int main(void){return middle();}')
        unit=self.path/'late.c'
        output=self.path/'late.s'
        for suffix,message in [('void answer(void);','conflicting declaration'),
                               ('int broken(void){return ~0;}','unexpected character')]:
            unit.write_text(prefix+suffix)
            output.write_text('preserved')
            result=self.run_tool([CC,str(unit),'-o',str(output)])
            self.assertNotEqual(result.returncode,0)
            self.assertIn(message,result.stderr)
            self.assertEqual(output.read_text(),'preserved')

    def test_capacity_and_lexical_failures_preserve_output(self):
        # Native kernel macro expansions now use the bounded 65,536-token pool.
        accepted=self.path/'extended-tokens.c';accepted.write_text('int main(){return 42;}'+('; '*17000))
        accepted_output=self.path/'extended-tokens.s'
        result=self.run_tool([CC,str(accepted),'-o',str(accepted_output)])
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertIn('fn_main:',accepted_output.read_text())
        cases=[('int main(){return 42;}'+('; '*66000),'token capacity exceeded'),
               ('int main(){int x=0;return '+('x='*150)+'0;}','too deeply nested'),
               ('int '+('a'*80)+';int main(){return 0;}','identifier exceeds'),
               ('int main(){return 0;} /* unfinished','unterminated block comment'),
               (r'''int main(){return '\x4ce3';}''','nine-trit character range'),
               ('#define BAD 1U\nint main(){return BAD;}','requires preprocessing'),
               ("#define BAD '",'invalid character macro'),
               ('#define BAD 1+2\nint main(){return BAD;}','requires preprocessing')]
        for source,message in cases:
            with self.subTest(message=message):
                c=self.path/'invalid.c';out=self.path/'protected.s'
                c.write_text(source);out.write_text('preserved')
                completed=self.run_tool([CC,str(c),'-o',str(out)])
                self.assertNotEqual(completed.returncode,0)
                self.assertIn(message,completed.stderr)
                self.assertEqual(out.read_text(),'preserved')

if __name__=='__main__': unittest.main(verbosity=2)
