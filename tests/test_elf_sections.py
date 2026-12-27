#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Real allocated ELF sections/NOBITS, cross-section relocations and guest execution."""
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
from k3ld import link,read_object
from k3elf import EH,SH
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'));VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
class Sections(unittest.TestCase):
    def test_vmlinux_partial_link_archive_resolution_and_rela(self):
        from k3elf import SYM, RELA
        from k3vmlinux import REL_FLAGS, note
        def unit(name, source):
            src=self.path/(name+'.c')
            src.write_text(source)
            obj=src.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',
                           src,'-o',obj])
            return obj

        root=unit('root','int mid(void); int hook(void) __attribute__((weak));'
                  'extern int table[4]; int *slot=&table[3];'
                  'int use(void){return mid()+(hook?hook():0);}')
        leaf=unit('leaf','int table[4]; int leaf(void){return table[0];}')
        mid=unit('mid','int leaf(void); int mid(void){return leaf();}')
        hook=unit('hook','int hook(void){return 5;}')
        plain=unit('plain','int held=3;')
        archive=self.path/'lib.a'
        self.run_tool(['ar','rcST',archive,leaf,mid,hook])
        out=self.path/'vmlinux.o'
        ld=[ROOT/'tools/k3-linux-ld','-z','noexecstack','-r','-o',out,'--whole-archive',root,
            '--no-whole-archive','--start-group',archive,plain,'--end-group']
        self.run_tool(ld)
        data=out.read_bytes()
        h=EH.unpack_from(data)
        self.assertEqual((h[1],h[7]),(1,REL_FLAGS))
        headers=[SH.unpack_from(data,h[6]+i*SH.size) for i in range(h[12])]
        def payload(s):
            return data[s[4]:s[4]+s[5]]
        names=payload(headers[h[13]])
        sections={names[s[0]:names.index(0,s[0])].decode():s for s in headers}
        self.assertEqual(payload(sections['.note.k3.abi']),note(3))
        self.assertEqual(sections['.note.GNU-stack'][2],0)
        self.assertEqual(sections['.bss'][1],8)
        symbols=list(SYM.iter_unpack(payload(sections['.symtab'])))
        strings=payload(sections['.strtab'])
        indices={strings[o:strings.index(0,o)].decode():i
                 for i,(o,b,*_) in enumerate(symbols) if b>>4}
        for name in ('fn_use','fn_mid','fn_leaf','g_held','g_table'):
            self.assertNotEqual(symbols[indices[name]][3],0)
        self.assertEqual(symbols[indices['fn_hook']][1:4],(32,0,0))
        self.assertEqual(headers[symbols[indices['g_table']][3]],sections['.bss'])
        relas=list(RELA.iter_unpack(payload(sections['.rela.data'])))
        self.assertIn((symbols[indices['g_slot']][4],indices['g_table'],24),
                      [(site,info>>32,addend) for site,info,addend in relas])
        failed=self.run_tool([*ld[:-1],root,ld[-1]],good=False)
        self.assertIn('duplicate export',failed.stderr)
        self.assertEqual(out.read_bytes(),data)

    def test_private_code_pool_observes_identity_and_relocation_targets(self):
        entry=self.path/'entry.s'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        start=entry.with_suffix('.o')
        self.run_tool([ASM,'-r',entry,'-o',start])
        objects=[start]
        for name,value in [('left',9),('right',12)]:
            src=self.path/(name+'.c')
            src.write_text(f"""
static int state={value};
static int same(int n) {{return n+1;}}
static int twice(int n) {{return same(n)+same(n);}}
static int local(void) {{return state;}}
static int callback(int n) {{return n-1;}}
int (*cb_{name})(int)=callback;
int {name}(void) {{return twice(4)+local();}}
""")
            objects.append(src.with_suffix('.o'))
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',objects[-1]])
        src=self.path/'main.c'
        src.write_text("""
int left(void); int right(void);
extern int (*cb_left)(int); extern int (*cb_right)(int);
int main(void) {
 if (cb_left==cb_right || cb_left(4)!=3 || cb_right(5)!=4) return 1;
 return left()+right()+1;
}
""")
        objects.append(src.with_suffix('.o'))
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',objects[-1]])
        inputs=[read_object(o) for o in objects]
        for unit in inputs[1:3]:
            text=next(s for s in unit['sections'] if s['name']=='.text')
            callback=next(s for s in unit['symbols'] if s['name']=='fn_callback')
            self.assertTrue(text['offset']<=callback['offset']<text['offset']+text['size'])
        for base in (1000000,3**27//2+1000):
            info={}
            words,_,layout=link(inputs,base,'_start',footprint=info)
            self.assertEqual(len(words),info['required_cells'])
            self.assertGreater(info['private_savings_cells'],0)
            a,b=[m['symbols'] for m in layout['modules'][1:3]]
            for fn in ('fn_same','fn_twice'):
                self.assertEqual(a[fn],b[fn])
            for fn in ('fn_local','fn_callback'):
                self.assertNotEqual(a[fn],b[fn])
            image=self.path/'private.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,*objects,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_exported_end_of_init_archive(self):
        entry=self.path/'entry.s'
        entry.write_text(""".global _start
.extern g___init_begin
.extern g_archive_end
_start: halt
.word g___init_begin
.word g_archive_end
""")
        archive=self.path/'archive.s'
        archive.write_text(""".section .init.rodata
.global g_archive
.global g_archive_end
g_archive:
.word -3812798742493
.word 3812798742493
g_archive_end:
""")
        objects=[]
        for source in (entry,archive):
            obj=source.with_suffix('.o')
            self.run_tool([ASM,'-r',source,'-o',obj])
            objects.append(read_object(obj))
        for base in (1000000,3**27//2+1000):
            words,_,layout=link(objects,base,'_start')
            exports=layout['exports']
            end=exports['g_archive_end']
            self.assertEqual(end,layout['modules'][1]['symbols']['g_archive_end'])
            self.assertEqual(end-exports['g_archive'],2)
            self.assertEqual(words[2]%3**27,end)
            self.assertTrue(exports['g___init_begin'] < end <= exports['g___init_end'])

    def test_kernel_lifetime_ranges(self):
        entry=self.path/'entry.s'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        unit=self.path/'ranges.c'
        unit.write_text("""
extern char __init_begin[], __init_end[], __start_rodata[], __end_rodata[];
extern char __con_initcall_start[], __con_initcall_end[];
extern char __start___ex_table[], __stop___ex_table[];
int ordinary = 3;
int zeros[5];
struct Info { int *task; unsigned long flags; int count; int cpu; };
extern int init_stack[];
struct Info init_thread_info __attribute__((section(".data..init_thread_info"))) = {&ordinary,0,1,0};
const int stable = 39;
int __attribute__((section(".init.data"))) early = 1;
int plus(int n) {return n+ordinary;}
int __attribute__((section(".init.text"))) boot(int n) {return plus(n)+early;}
int main(void) {
 if ((unsigned long)__init_begin % 729 || (unsigned long)__init_end % 729) return 1;
 if ((unsigned long)boot < (unsigned long)__init_begin ||
     (unsigned long)&early >= (unsigned long)__init_end) return 2;
 if ((unsigned long)&stable < (unsigned long)__start_rodata ||
     (unsigned long)&stable >= (unsigned long)__end_rodata) return 3;
 if (__con_initcall_start != __con_initcall_end || __start___ex_table != __stop___ex_table) return 4;
 if ((int *)&init_thread_info != init_stack || init_stack[6560] || zeros[4]) return 5;
 init_stack[6560] = *init_thread_info.task;
 if (init_stack[6560] != ordinary) return 6;
 return boot(stable)-early;
}
""")
        start=entry.with_suffix('.o')
        obj=unit.with_suffix('.o')
        self.run_tool([ASM,'-r',entry,'-o',start])
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
        native=read_object(obj)
        edges={r['symbol'] for r in native['relocations'] if r['type']=='REL17'}
        self.assertTrue({'fn_plus','fn_boot'} <= edges)
        for base in (1000000,3**27//2+1000):
            footprint={}
            words,_,layout=link([read_object(start),native],base,'_start',footprint=footprint)
            self.assertEqual(len(words),footprint['required_cells'])
            symbols=layout['exports']
            for name in ('fn_boot','g_early'):
                self.assertLessEqual(symbols['g___init_begin'],symbols[name])
                self.assertLess(symbols[name],symbols['g___init_end'])
            for name,lo,hi in [('g_ordinary','g__sdata','g__edata'),
                               ('fn_plus','g__stext','g__etext'),
                               ('fn_boot','g__sinittext','g__einittext'),
                               ('g_zeros','g___bss_start','g___bss_stop')]:
                self.assertLessEqual(symbols[lo],symbols[name])
                self.assertLess(symbols[name],symbols[hi])
            self.assertEqual(symbols['g_init_stack']%6561,0)
            self.assertEqual(symbols['g___end_init_stack']-symbols['g_init_stack'],6561)
            self.assertLessEqual(symbols['g__edata'],symbols['g___init_begin'])
            self.assertLessEqual(symbols['g___init_end'],symbols['g___bss_start'])
            image=self.path/'ranges.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def setUp(self):self.tmp=tempfile.TemporaryDirectory();self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def run_tool(self,args,good=True):
        r=subprocess.run(list(map(str,args)),capture_output=True,text=True,timeout=90)
        self.assertEqual(r.returncode==0,good,(args,r.stdout,r.stderr));return r
    def compile(self):
        source=self.path/'unit.c';obj=self.path/'unit.o'
        source.write_text('''const int readonly=1;int value=41;int *pointer=&value;int zero[9];
int main(void){if(zero[0] || zero[8])return -1;zero[2]=*pointer+readonly;return zero[2];}''')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj]);return obj
    def test_callback_edges_follow_deferred_callers(self):
        unit=self.path/'callbacks.c'
        unit.write_text("""
extern int absent(void);
extern void install(int (*fn)(void));
static int dead(void){return absent();}
static inline void never(void){install(dead);}
static int live(void){return 42;}
static void register_it(void){install(live);}
static int stored(void){return 7;}
int (*handler)(void)=stored;
void root(void){register_it();}
""")
        obj=unit.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
        native=read_object(obj)
        names={s['name'] for s in native['symbols']}
        self.assertTrue({'fn_stored','fn_live','fn_register_it'}<=names)
        self.assertFalse({'fn_dead','fn_never'} & names)
        self.assertNotIn('fn_absent',{r['symbol'] for r in native['relocations']})

    def test_private_call_closure_in_sectioned_objects(self):
        src=self.path/'closure.c'
        obj=src.with_suffix('.o')
        cmd=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj]
        src.write_text('''extern int absent(void);
static int dead(void){return absent();}
static inline int unused(void){return dead();}
static unsigned leaf(unsigned x){return x*7u;}
static int callback(void){return leaf(6);}
int (*handler)(void)=callback;
static int outer(int x){return x ? outer(x-1) : handler();}
int entry(void){return outer(1);}''')
        self.run_tool(cmd)
        native=read_object(obj)
        names={s['name'] for s in native['symbols']}
        self.assertTrue({'fn_outer','fn_callback','fn_leaf','fn___k3u_mul'}<=names)
        self.assertFalse({'fn_dead','fn_unused'} & names)
        self.assertNotIn('fn_absent',{r['symbol'] for r in native['relocations']})
        src.write_text('static int hidden(void){return 42;} void root(void){asm("    call fn_hidden");}')
        self.run_tool(cmd)
        self.assertIn('fn_hidden',{s['name'] for s in read_object(obj)['symbols']})
        src.write_text('static int unused(void){return unknown_name;}')
        self.run_tool(cmd,good=False)

    def test_forward_static_table_keeps_local_linkage(self):
        src=self.path/'table.c'
        obj=src.with_suffix('.o')
        cmd=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj]
        prefix='struct step {int id;};static struct step steps[];'
        src.write_text(prefix+'struct step *get(int i){return steps+i;}'
                       'static struct step steps[]={[0]={1},[8]={42}};'
                       '_Static_assert(sizeof(steps)==9,"completed");')
        self.run_tool(cmd)
        native=read_object(obj)
        self.assertEqual([s['global'] for s in native['symbols'] if s['name']=='g_steps'],[False])
        self.assertIn('g_steps',{r['symbol'] for r in native['relocations']})
        original=obj.read_bytes()
        for suffix in ('','int steps[1];','static int steps[]={1};',
                       'struct step steps[]={{1}};', 'extern struct step steps[];'):
            src.write_text(prefix+suffix)
            self.run_tool(cmd,good=False)
            self.assertEqual(obj.read_bytes(),original)

    def test_sparse_descriptor_array_relocations(self):
        src=self.path/'sparse.c'
        obj=src.with_suffix('.o')
        src.write_text('''struct entry {int tag;int *p;int extra;};
int shared=20;
struct entry ring[6561]={
 [6560]={.tag=22,.p=&shared},
 [2]={.tag=4,.p=&shared},[2]={.extra=7},
 [0]={.tag=1}};
int main(void){
 if(ring[2].tag || ring[2].p || ring[2].extra!=7)return -1;
 if(ring[6559].tag || ring[0].tag!=1)return -2;
 return ring[6560].tag+*ring[6560].p;
}''')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
        native=read_object(obj)
        pos=next(s['offset'] for s in native['symbols'] if s['name']=='g_ring')
        refs=[r['offset'] for r in native['relocations'] if r['symbol']=='g_shared']
        self.assertEqual(refs,[pos+6560*3+1])
        asm=self.path/'start.s';start=asm.with_suffix('.o')
        asm.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',asm,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'sparse.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_large_referenced_record_layout_without_materializing_it(self):
        src=self.path/'layout.c'
        obj=src.with_suffix('.o')
        cmd=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj]
        record='struct trace { int used; char buf[8191]; };'
        src.write_text(record+"""
_Static_assert(sizeof(struct trace)==8192,"layout");
extern struct trace trace;
int tail(void){return trace.buf[8190];}
""")
        self.run_tool(cmd)
        original=obj.read_bytes()
        self.assertIn('g_trace',{r['symbol'] for r in read_object(obj)['relocations']})
        for decl in ('struct trace x;', 'struct trace a[2];',
                     'int f(void){struct trace x;return x.used;}',
                     'struct bad {char a[531441];int b;};'):
            src.write_text(record+decl)
            self.run_tool(cmd,good=False)
            self.assertEqual(obj.read_bytes(),original)

    def test_large_zero_fill_does_not_consume_initializer_or_stack_storage(self):
        source=self.path/'large.c'
        obj=source.with_suffix('.o')
        cmd=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj]
        source.write_text('static char ring[177147];int n[2]={1,2};int get(void){return ring[177146]+n[1];}')
        self.run_tool(cmd)
        native=read_object(obj)
        bss=next(s for s in native['sections'] if s['name']=='.bss')
        self.assertEqual(bss['size'],177147)
        self.assertLess(obj.stat().st_size,177147)
        for invalid in ['int x[531442];','int x[177147]={0};',
                        'int f(void){int x[177147];return x[0];}',
                        'struct Big {char data[177147];};struct Big b;']:
            source.write_text(invalid)
            self.run_tool(cmd,good=False)

    def test_setup_table_collects_private_records_and_relocates_fields(self):
        objects=[]
        for i,tag in enumerate(('A','B')):
            source=self.path/f'option{i}.c'
            obj=source.with_suffix('.o')
            source.write_text('''struct param { const char *name; int (*fn)(char *); int early; };
static int parse(char *arg){return arg[0]-45;}
static const char key[] __attribute__((section(".init.rodata"))) __attribute__((aligned(1)))="'''+tag+'''";
static struct param option __attribute__((used,section(".init.setup"),aligned(__alignof__(struct param))))={key,parse,'''+str(i)+'''};
''')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj])
            sections={s['name']:s['size'] for s in read_object(obj)['sections']}
            self.assertEqual((sections['.init.setup'],sections['.init.rodata']),(3,2))
            objects.append(obj)
        reader=self.path/'reader.c'
        reader.write_text('''struct param { const char *name; int (*fn)(char *); int early; };
extern const struct param __setup_start[],__setup_end[];
int main(void){
 const struct param *a=__setup_start,*b=a+1;
 if(b+1!=__setup_end || a->early || !b->early)return -1;
 if(a->name[0]!=65 || b->name[0]!=66)return -2;
 return a->fn((char *)a->name)+b->fn((char *)b->name)+b->early;
}''')
        obj=reader.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',reader,'-o',obj])
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'params.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_builtin_parameter_sets_move_independently_of_setup(self):
        objects=[]
        declarations="""struct param { const char *name; void *mod; int (*read)(int *);
                       unsigned int perm; int level; unsigned int flags; int *arg; };
struct setup {const char *name; int (*fn)(int *); int early;};
"""
        for i in (20,21):
            unit=self.path/f'param{i}.c'
            unit.write_text(declarations+"""
static int read(int *n){return *n;}
static int value="""+str(i)+""";
static const char meta[] __attribute__((used,section(".modinfo")))="x=1";
static const struct param p __attribute__((used,section("__param")))={"x",0,read,0644,-1,0,&value};
static struct setup s __attribute__((used,section(".init.setup")))={"y",read,1};
const struct param *get"""+str(i)+"""(void){return &p;}
""")
            obj=unit.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
            sizes={s['name']:s['size'] for s in read_object(obj)['sections']}
            self.assertEqual((sizes['__param'],sizes['.modinfo'],sizes['.init.setup']),(7,4,3))
            objects.append(obj)
        unit=self.path/'params.c'
        unit.write_text(declarations+"""
extern const struct param __start___param[],__stop___param[];
extern const struct setup __setup_start[],__setup_end[];
const struct param *get20(void);
const struct param *get21(void);
int main(void){
 const struct param *a=__start___param,*b=a+1;
 if(b+1!=__stop___param || get20()!=a || get21()!=b)return -1;
 if(a->perm!=0644 || b->level!=-1 || a->name[0]!='x')return -2;
 if(__setup_start+2!=__setup_end || __setup_start[1].name[0]!='y')return -3;
 return a->read(a->arg)+b->read(b->arg)+__setup_start[1].early;
}""")
        obj=unit.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'metadata.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_scheduler_forward_and_backward_relative_branches(self):
        src=self.path/'edges.s';obj=src.with_suffix('.o')
        src.write_text('.section .text\n.global _start\n_start: ldi r0,#0\n'
                       'brz r0, schedule\nfinish: halt\n.section .sched.text\n'
                       'schedule: li r0,#42\nbrp r0, finish\n')
        self.run_tool([ASM,'-r',src,'-o',obj])
        self.assertEqual(sum(r['type']=='REL17' for r in read_object(obj)['relocations']),2)
        data=self.path/'other.s';other=data.with_suffix('.o')
        data.write_text('.section .data\n.space 31\n')
        self.run_tool([ASM,'-r',data,'-o',other])
        image=self.path/'edges.k3b'
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',1000000,obj,other,'-o',image])
        run=self.run_tool([VM,'-d',image])
        self.assertIn('r0 = 42\n',run.stdout)

    def test_irq_scheduler_and_normal_text_relocations(self):
        src=self.path/'edges.s';obj=src.with_suffix('.o')
        src.write_text('.section .text\n.global _start\n_start: ldi r0,#0\n'
                       'brz r0, irq\nfinish: halt\n.section .softirqentry.text\n'
                       'irq: ldi r0,#1\nbrp r0, schedule\n.section .sched.text\n'
                       'schedule: li r0,#42\nbrp r0, finish\n')
        self.run_tool([ASM,'-r',src,'-o',obj])
        self.assertEqual(sum(r['type']=='REL17' for r in read_object(obj)['relocations']),3)
        data=self.path/'other.s';other=data.with_suffix('.o')
        data.write_text('.section .data\n.space 31\n.section .softirqentry.text\n.space 3\n.section .sched.text\n.space 3\n')
        self.run_tool([ASM,'-r',data,'-o',other])
        objs=[read_object(x) for x in (obj,other)]
        exports=link(objs,1000000,'_start')[2]['exports']
        for name in ('softirqentry','sched'):
            section='.'+name+'.text'
            size=sum(sec['size'] for o in objs for sec in o['sections'] if sec['name']==section)
            self.assertEqual(exports[f'g___{name}_text_end']-exports[f'g___{name}_text_start'],size)
        self.assertEqual(exports['g___softirqentry_text_end'],exports['g___sched_text_start'])
        image=self.path/'edges.k3b'
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',1000000,obj,other,'-o',image])
        run=self.run_tool([VM,'-d',image])
        self.assertIn('r0 = 42\n',run.stdout)

    def test_constant_control_keeps_goto_entries_and_checks_inactive_arms(self):
        unit=self.path/'conditions.c'; obj=unit.with_suffix('.o')
        unit.write_text("""
extern int unused_external(void);
static inline int dead_predicate(void) { return unused_external(); }
int side;
int note(void) { side++;return 3; }
int check(int n) {
 int x=0;
 if (n) goto inside;
 if (!__builtin_constant_p(n)) x++;
 else if(n) unused_external();
 if (0) { inside: x+=10; }
 do { x++; } while (0 && dead_predicate());
 if (n && (1 || unused_external())) x++;
 x+=0 && unused_external();
 x+=1 || unused_external();
 x+=1 && note();
 x+=0 || note();
 return x;
}
int main(void) {
 if (check(0)!=5 || check(1)!=15 || side!=4) return 1;
 return 42;
}
""")
        cmd=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj]
        self.run_tool(cmd)
        native=read_object(obj)
        self.assertNotIn('fn_unused_external',{r['symbol'] for r in native['relocations']})
        self.assertNotIn('fn_dead_predicate',{s['name'] for s in native['symbols']})
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        image=self.path/'conditions.k3b'
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',3**27//2+1000,start,obj,'-o',image])
        run=self.run_tool([VM,'--stack','2000000','-d',image])
        self.assertIn('r0 = 42\n',run.stdout)
        self.assertIn('r7 = 2000000\n',run.stdout)
        unit.write_text('int f(void){if(0)return unknown_name;return 1;}')
        self.run_tool(cmd,False)

    def test_private_natural_projections_preserve_store_and_call_state(self):
        objects=[]
        for i in (1,2):
            unit=self.path/f'projection{i}.c'
            unit.write_text(f"""
int project{i}(int x,int u,int v,int keep,int fifth){{
 volatile unsigned char c;
 volatile unsigned short s;
 c=x; s=x;
 return c==u && s==v && keep==17 && fifth==31;
}}
""")
            obj=unit.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
            native=read_object(obj)
            helpers=[s['name'] for s in native['symbols'] if not s['global'] and s['name'].startswith('__k3_project_')]
            self.assertCountEqual(helpers,['__k3_project_u9','__k3_project_u18'])
            objects.append(obj)
        src=['int project1(int,int,int,int,int); int project2(int,int,int,int,int); int main(void){']
        for x in [0,-1,1,-3**9,3**9,3**18-1,3**27//2,-(3**27//2)]:
            for i in (1,2):
                src.append(f'if(!project{i}({x},{x%3**9},{x%3**18},17,31)) return 1;')
        unit=self.path/'main.c'
        unit.write_text('\n'.join(src+['return 42;}']))
        obj=unit.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'project.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_cpuidle_ranges_and_cross_section_calls(self):
        cc=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections']
        objects=[]
        for i in (1,2):
            unit=self.path/f'idle{i}.c'
            unit.write_text(f"""
int __attribute__((__noinline__)) __attribute__((__no_instrument_function__)) __attribute((__section__(".cpuidle.text"))) idle{i}(int);
int __attribute__((section(".sched.text"))) sched{i}(int n) {{return n + {i};}}
int __attribute__((__noinline__,__no_instrument_function__,__section__(".noinstr.text"))) critical{i}(int);
int critical{i}(int n) {{return sched{i}(n);}}
int idle{i}(int n) {{return critical{i}(n);}}
""")
            obj=unit.with_suffix('.o')
            self.run_tool([*cc,unit,'-o',obj])
            sections=read_object(obj)['sections']
            self.assertEqual([s['name'] for s in sections[-3:]],['.cpuidle.text','.sched.text','.noinstr.text'])
            objects.append(obj)
        unit=self.path/'idle-main.c'
        unit.write_text("""
extern char __cpuidle_text_start[],__cpuidle_text_end[];
extern char __noinstr_text_start[],__noinstr_text_end[],__sched_text_end[];
int critical1(int); int critical2(int);
int idle1(int); int idle2(int); int sched1(int);
int main(void) {
 unsigned long lo=(unsigned long)__cpuidle_text_start,hi=(unsigned long)__cpuidle_text_end;
 if ((unsigned long)idle1!=lo || (unsigned long)idle2<=lo || (unsigned long)idle2>=hi) return -1;
 if ((unsigned long)sched1!=hi) return -2;
 lo=(unsigned long)__noinstr_text_start;
 hi=(unsigned long)__noinstr_text_end;
 if (lo!=(unsigned long)__sched_text_end || (unsigned long)critical1!=lo) return -3;
 if ((unsigned long)critical2<=lo || (unsigned long)critical2>=hi) return -4;
 return idle2(idle1(39));
}
""")
        obj=unit.with_suffix('.o')
        self.run_tool([*cc,unit,'-o',obj])
        entry=self.path/'start.s'; start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'idle.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)
        unit.write_text('int __attribute__((section(".cpuidle.text"))) f(void);\n'
                        'int __attribute__((section(".sched.text"))) f(void){return 0;}\n')
        self.run_tool([*cc,unit,'-o',obj],good=False)

        for invalid in ('int __attribute__((section(".noinstr.text"))) data;',
                        'int __attribute__((section(".noinstr.text"))) f(void);'
                        'int __attribute__((section(".sched.text"))) f(void){return 0;}'):
            unit.write_text(invalid)
            self.run_tool([*cc,unit,'-o',obj],good=False)

    def test_sched_class_tables_are_contiguous_and_ordered(self):
        cc=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections']
        objects=[]
        for name,value in [('idle',2),('rt',40)]:
            src=self.path/(name+'.c')
            src.write_text(f"""
struct sched_class {{int (*pick)(void);int id;}};
int pick_{name}(void){{return {value};}}
const struct sched_class {name}_sched_class
 __attribute__((section("__" "{name}" "_sched_class")))={{pick_{name},{value}}};
""")
            obj=src.with_suffix('.o')
            self.run_tool([*cc,src,'-o',obj])
            objects.append(obj)
        src=self.path/'classes.c'
        src.write_text("""
struct sched_class {int (*pick)(void);int id;};
extern const struct sched_class __sched_class_highest[],__sched_class_lowest[];
extern const struct sched_class rt_sched_class,idle_sched_class;
int main(void){
 const struct sched_class *first=__sched_class_highest;
 if(__sched_class_lowest-first!=2 || first!=&rt_sched_class || first+1!=&idle_sched_class)return 1;
 if(first[0].id!=40 || first[1].id!=2)return 2;
 return first[0].pick()+first[1].pick();
}
""")
        obj=src.with_suffix('.o')
        self.run_tool([*cc,src,'-o',obj])
        entry=self.path/'entry.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        image=self.path/'classes.k3b'
        linker=[sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM]
        for base in (1000000,3**27//2+1000):
            self.run_tool([*linker,'--base',base,start,*objects,obj,'-o',image])
            self.assertIn('r0 = 42\n',self.run_tool([VM,'--stack','2000000','-d',image]).stdout)
        self.run_tool([*linker,start,*objects,objects[0],obj,'-o',image],good=False)
        src.write_text('const int wrong __attribute__((section("__rt_sched_class")))=1;')
        self.run_tool([*cc,src,'-o',obj],good=False)

    def test_scheduler_text_bounds_and_calls(self):
        objects=[]
        for i in (20,21):
            unit=self.path/f'sched{i}.c'
            unit.write_text(f"""
int delta{i}=1;
int bump{i}(int n){{return n+delta{i};}}
int __attribute__((section(".sched.text"))) work{i}(void){{return bump{i}({i});}}
int (*ptr{i})(void)=work{i};
""")
            obj=unit.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
            self.assertEqual(read_object(obj)['sections'][-1]['name'],'.sched.text')
            objects.append(obj)
        unit=self.path/'read.c'
        unit.write_text("""
extern char __sched_text_start[],__sched_text_end[];
int work20(void);int work21(void);int bump20(int);
extern int (*ptr20)(void);extern int (*ptr21)(void);
int main(void){
 unsigned long lo=(unsigned long)__sched_text_start,hi=(unsigned long)__sched_text_end;
 if((unsigned long)work20!=lo || (unsigned long)work21>=hi || (unsigned long)bump20>=lo)return -1;
 if(ptr20!=work20 || ptr21!=work21)return -2;
 return ptr20()+work21()-1;
}""")
        obj=unit.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'schedule.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_literals_only_needed_at_compile_time_use_no_image_cells(self):
        source=self.path/'pool.c';obj=source.with_suffix('.o')
        source.write_text("""
_Static_assert(sizeof("size only")==10,"diagnostic");
char name[]="copied";
const char *key="retained";
int f(int n){return "actual"[n]+key[n];}
""")
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj])
        native=read_object(obj)
        literals=[s for s in native['symbols'] if s['name'].startswith('__str_')]
        self.assertEqual(len(literals),2)
        self.assertEqual(next(s['size'] for s in native['sections'] if s['name']=='.k3.literals'),16)

    def test_private_signed_and_lattice_helpers_share_relocated_code(self):
        entry=self.path/'entry.s'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        start=entry.with_suffix('.o')
        self.run_tool([ASM,'-r',entry,'-o',start])
        objects=[start]
        for name,body in [('a','int a(int x,int y){return (x/y)|1;}'),
                          ('b','int b(int x,int y){if(!y)return -1;return (x/y)&13;}'),
                          ('main','int a(int,int); int b(int,int); int main(void){return a(87,3)+b(39,3);}')]:
            src=self.path/(name+'.c')
            src.write_text(body)
            obj=src.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
            objects.append(obj)
        inputs=[read_object(o) for o in objects]
        section=next(s for s in inputs[1]['sections'] if s['name']=='.k3.arith')
        for base in (1000000,3**27//2+1000):
            info={}
            words,_,layout=link(inputs,base,'_start',footprint=info)
            self.assertEqual(info['distinct_runtimes'],1)
            self.assertEqual(info['pooled_savings_cells'],section['size'])
            self.assertEqual([r['pooled_savings_cells'] for r in info['contributions']],
                             [0,0,section['size'],0])
            self.assertEqual(sum(r['required_cells'] for r in info['contributions']),len(words))
            self.assertNotIn('__k3_divmod',layout['exports'])
            image=self.path/'signed.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,*objects,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-d',image])
            # 29 has low trit -1. Its lattice join with 1 is 31, plus 13.
            self.assertIn('r0 = 44\n',result.stdout)
            self.assertIn('r7 = 2000000\n',result.stdout)
        ref=next(r for r in inputs[1]['relocations'] if r['offset']>=section['offset'])
        ref.update(symbol='fn_main',type='ABS27')
        with self.assertRaisesRegex(ValueError,'external arithmetic runtime'):
            link(inputs,1000000,'_start')

    def test_arithmetic_pool_uses_normalized_local_relocations(self):
        units=[]
        for i in (1,2):
            src=self.path/f'div{i}.c'
            # Different sizes and local labels before the private runtime.
            src.write_text(f'unsigned part{i}(unsigned n,unsigned d){{'+
                           ('if(!n)return 0;' if i==2 else '')+'return n/d;}')
            obj=src.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
            units.append(obj)
        src=self.path/'caller.c'
        src.write_text("""unsigned part1(unsigned,unsigned);unsigned part2(unsigned,unsigned);
int main(void){return part1(84,4)+part2(105,5);}""")
        obj=src.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        inputs=[read_object(x) for x in [start,obj,*units]]
        section=next(s for s in inputs[-1]['sections'] if s['name']=='.k3.uword')
        for base in (1000000,3**27//2+1000):
            info={}
            words,_,layout=link(inputs,base,'_start',footprint=info)
            self.assertEqual(info['distinct_runtimes'],1)
            self.assertEqual(info['runtime_cells'],section['size'])
            self.assertEqual(len(words),sum(len(o['words']) for o in inputs)-section['size'])
            self.assertFalse(any(k.startswith('fn___k3u_') for k in layout['exports']))
            image=self.path/'arith.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,obj,*units,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)
        # Identical opcodes with different targets cannot share a copy.
        ref=next(r for r in inputs[-1]['relocations']
                 if r['offset']>=section['offset'] and r['type']=='ABS27')
        ref['addend']+=1
        link(inputs,1000000,'_start',footprint=info)
        self.assertEqual(info['distinct_runtimes'],2)
        ref['symbol']='fn_main'
        with self.assertRaisesRegex(ValueError,'external arithmetic runtime reference'):
            link(inputs,1000000,'_start')

    def test_private_literal_records_pool_across_units(self):
        objects=[]
        for i in (1,2):
            src=self.path/f'lit{i}.c'
            src.write_text(r'const char *s%d="A\0B"; char data%d[]="A\0B";' % (i,i))
            obj=src.with_suffix('.o')
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
            objects.append(obj)
        src=self.path/'entry.c'
        src.write_text(r"""
extern const char *s1,*s2;
extern char data1[],data2[];
const char *other="A\0C";
int main(void){
 if(s1!=s2 || s1==other || s1[1] || s2[2]!='B' || other[2]!='C')return -1;
 data1[2]='X';
 if(data2[2]!='B' || s1[2]!='B')return -2;
 return 42;
}""")
        obj=src.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
        objects.append(obj)
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        inputs=[read_object(x) for x in [start,*objects]]
        for base in (1000000,3**27//2+1000):
            counts={}
            words,_,_=link(inputs,base,'_start',footprint=counts)
            self.assertEqual(counts['pooled_savings_cells'],4)
            self.assertEqual(counts['excess_cells'],0)
            self.assertEqual(counts['required_cells'],len(words))
            self.assertEqual(len(words),sum(len(o['words']) for o in inputs)-4)
            image=self.path/'lit.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,*objects,'-o',image])
            self.assertIn('r0 = 42\n',self.run_tool([VM,'--stack','2000000','-d',image]).stdout)
        footprint={}
        with self.assertRaisesRegex(ValueError,'undefined symbol'):
            link([inputs[0],inputs[1],inputs[3]],1000000,'_start',footprint=footprint)
        self.assertEqual(footprint['literal_cells'],8)
        self.assertEqual(footprint['distinct_literals'],2)
        self.assertLess(footprint['placed_cells'],footprint['capacity_cells'])
        unit=inputs[1]
        first=next(s['offset'] for s in unit['sections'] if s['name']=='.k3.literals')
        unit['relocations'].append(dict(offset=first,type='ABS27',symbol='g_s1',addend=0))
        with self.assertRaisesRegex(ValueError,'relocation in literal'):
            link(inputs,1000000,'_start')
        unit['relocations'].pop()
        unit['words'][first+3]=1
        with self.assertRaisesRegex(ValueError,'invalid literal record'):
            link(inputs,1000000,'_start')

    def test_local_init_storage(self):
        source=self.path/'early.c';obj=source.with_suffix('.o')
        source.write_text("""
int early(void){
 static int done __attribute__((section(".init.data")));
 static char tmp[512] __attribute__((section(".init.data")));
 tmp[511]=done++;
 return tmp[511];
}""")
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj])
        native=read_object(obj)
        section,=[s for s in native['sections'] if s['name']=='.init.data']
        self.assertEqual(section['size'],513)
        locals_=[s for s in native['symbols'] if s['name'].startswith('g_.local.')]
        self.assertEqual(sorted(s['offset']-section['offset'] for s in locals_),[0,1])

    def test_local_static_string_table(self):
        source=self.path/'table.c'
        source.write_text("""int lookup(int n){
 static const char *const names[]={"abc","xyz","bye",};
 if(sizeof(names)!=3)return -1;
 return names[n][0];
}""")
        obj=self.path/'table.o'
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj])
        native=read_object(obj)
        table,=[s for s in native['symbols'] if s['name'].startswith('g_.local.')]
        refs={r['offset'] for r in native['relocations'] if r['symbol'].startswith('__str_')}
        self.assertTrue(set(range(table['offset'],table['offset']+3))<=refs)

    def test_actual_sections_cross_relocations_and_nobits_execute(self):
        obj=self.compile();native=read_object(obj)
        self.assertEqual(native['version'],2);self.assertEqual([s['name'] for s in native['sections']],['.text','.rodata','.data','.bss'])
        readelf=self.run_tool(['readelf','-SW',obj]).stdout
        for name in ['.text','.rodata','.data','.bss','.rela.text','.rela.data']:self.assertIn(name,readelf)
        self.assertIn('NOBITS',readelf)
        bss=native['sections'][-1];self.assertEqual(bss['size'],9)
        entry=self.path/'entry.s';startup=self.path/'entry.o'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',startup])
        # Compare actual sectioned ELF and its native K3O representation.
        import json
        raw=self.path/'unit.k3o';raw.write_text(json.dumps(native))
        for base in [1000000,(3**27-1)//2+1000]:
            images=[]
            for candidate in [obj,raw]:
                image=self.path/(candidate.suffix+'.k3b')
                self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,startup,candidate,'-o',image]);images.append(image.read_bytes())
                result=self.run_tool([VM,'--stack','2000000','-d',image]);self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
            self.assertEqual(images[0],images[1])
    def test_linux_build_note_octets_and_integrity(self):
        import struct
        src=self.path/'metadata.c';obj=src.with_suffix('.o')
        command=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj]
        template="""
static const struct {unsigned int s,t,lto; char salt[6];}
 notes __attribute__((used,section(".k3.linux.notes")))={256,257,%d,"salt!"};
int main(void){return 42;}
"""
        for lto in (0,1):
            src.write_text(template%lto)
            self.run_tool(command)
            native=read_object(obj)
            cells=next(x for x in native['sections'] if x['name']=='.k3.linux.notes')
            self.assertEqual(cells['size'],9)
            raw=obj.read_bytes()
            expected=(struct.pack('<III8s8s',6,6,256,b'Linux',b'salt!')+
                      struct.pack('<III8sI',6,4,257,b'Linux',lto))
            self.assertEqual(raw.count(expected),1)
            for base in (1000000, (3**27-1)//2-4):
                footprint={}
                words,_,layout=link([native],base,'fn_main',footprint=footprint)
                start=layout['exports']['g___start_notes']-base
                stop=layout['exports']['g___stop_notes']-base
                self.assertEqual(bytes(words[start:stop]),expected)
                self.assertEqual(footprint['note_octets'],len(expected))
                self.assertEqual(footprint['required_cells'],len(words))
                self.assertEqual(footprint['input_cells']-footprint['pooled_savings_cells']+
                                 footprint['padding_cells']+len(expected),len(words))
            self.assertIn('.note.Linux',self.run_tool(['readelf','-n',obj]).stdout)
            obj.write_bytes(raw.replace(expected,expected[:-1]+b'X'))
            with self.assertRaises(ValueError):read_object(obj)
        src.write_text(template%2)
        self.run_tool(command,False)
    def test_weak_timestamp_record_and_banner_override(self):
        def unit(name,code):
            src=self.path/(name+'.c');obj=src.with_suffix('.o')
            src.write_text('struct uts {int rev;};'+code)
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
            return obj
        fallback=unit('fallback',"""
extern struct uts identity;
extern const char banner[];
struct uts identity __attribute__((weak));
const char banner[] __attribute__((weak));
struct uts identity={1};
const char banner[]="a";
int read_version(void){return identity.rev+banner[0]-'a';}
""")
        strong=unit('final','struct uts identity={41};const char banner[]="bb";')
        self.assertCountEqual(read_object(fallback)['weak'],['g_identity','g_banner'])
        entry=self.path/'entry.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_read_version\n_start: li r7,#2000000\ncall fn_read_version\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for inputs,expected in [([fallback],1),([strong,fallback],42),([fallback,strong],42)]:
            image=self.path/'version.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',1000000,
                           start,*inputs,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn(f'r0 = {expected}\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)
    def test_weak_function_binding_and_unresolved_address(self):
        def unit(name,source):
            src=self.path/(name+'.c');obj=src.with_suffix('.o');src.write_text(source)
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,'-o',obj])
            return obj
        weak=unit('fallback','int __attribute__((weak)) hook(void);'
                  'int hook(void){return 7;}int invoke(void){return hook();}')
        alt=unit('alt','int __attribute__((__weak__)) hook(void){return 8;}')
        strong=unit('strong','int hook(void){return 42;}')
        caller=unit('caller','int hook(void) __attribute__((weak));'
                    'int main(void){int (*p)(void)=hook;return p?p():77;}')
        self.assertIn('WEAK',self.run_tool(['readelf','-sW',weak]).stdout)
        self.assertEqual(read_object(caller)['weak'],['fn_hook'])
        for name in ['main','invoke']:
            entry=self.path/'start.s';start=self.path/'start.o'
            entry.write_text(f'.global _start\n.extern fn_{name}\n_start: li r7,#2000000\ncall fn_{name}\nhalt\n')
            self.run_tool([ASM,'-r',entry,'-o',start])
            cases=[([weak],7),([weak,alt],7),([alt,weak],8),([strong,weak],42),([weak,strong],42)]
            if name=='main':cases.append(([],77))
            for group,expected in cases:
                image=self.path/'guest.k3b'
                self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',1000000,
                               start,caller,*group,'-o',image])
                run=self.run_tool([VM,'--stack','2000000','-d',image])
                self.assertIn(f'r0 = {expected}\n',run.stdout)
                self.assertIn('r7 = 2000000\n',run.stdout)
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,start,weak,strong,strong,
                       '-o',self.path/'bad.k3b'],False)
        for code in ('static int f(void) __attribute__((weak));','int x __attribute__((weak));'):
            src=self.path/'bad.c';src.write_text(code)
            self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',src,
                           '-o',self.path/'bad.o'],False)
    def test_initial_thread_section_reserves_full_stack(self):
        import json
        source=self.path/'stack.c';obj=source.with_suffix('.o')
        cc=[ROOT/'tools/k3-linux-cc','--k3-object-format=elf-sections','-c',source,'-o',obj]
        source.write_text("""
struct Info { int *task; unsigned long flags; int count; int cpu; };
int owner = 41;
extern int init_stack[];
struct Info init_thread_info __attribute__((section(".data..init_thread_info"))) = {&owner,0,1,0};
int check(void){
    if((int *)&init_thread_info != init_stack || init_stack[6560])return -1;
    init_stack[6560] = *init_thread_info.task + init_thread_info.count;
    return init_stack[6560];
}
""")
        self.run_tool(cc)
        native=read_object(obj)
        self.assertEqual(native['sections'][-1]['name'],'.data..init_thread_info')
        entry=self.path/'boot.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_check\n_start: li r7,#2000000\ncall fn_check\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        image=self.path/'stack.k3b';layout=self.path/'layout.json'
        for base in [1000000,3812798743493]:
            command=[sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--map',layout,
                     '--base',base,start,obj,'-o',image]
            self.run_tool(command)
            symbols=json.loads(layout.read_text())['exports']
            low=symbols['g_init_stack']
            self.assertEqual(low%6561,0)
            self.assertEqual(symbols['g_init_thread_info'],low)
            self.assertEqual(symbols['g___end_init_stack'],low+6561)
            self.assertIn('r0 = 42\n',self.run_tool([VM,'--stack','2000000','-d',image]).stdout)
        source.write_text('struct S{int x;};struct S init_thread_info __attribute__((section(".data..init_thread_info")))={1};')
        self.run_tool(cc)
        self.run_tool(command,False)

    def test_ordered_initcall_levels_and_empty_level_bounds(self):
        unit=self.path/'levels.c'
        header='typedef int (*callback)(void);\n'
        records=''
        names=['7','rootfs','4s','early','4','6','5s','5']
        for i,name in enumerate(names):
            records+=f'static int f{i}(void){{return {i};}}\n'
            records+=f'static callback c{i} __attribute__((used,section(".initcall{name}.init")))=f{i};\n'
        unit.write_text(header+records+"""
static int console(void){return 42;}
static callback con __attribute__((used,section(".con_initcall.init")))=console;
extern callback __initcall_start[],__initcall0_start[],__initcall4_start[],__initcall5_start[];
extern callback __initcall6_start[],__initcall7_start[],__initcall_end[];
extern callback __con_initcall_start[],__con_initcall_end[];
int main(void){
 callback *p=__initcall_start;
 if(__initcall_end-p!=8 || __initcall0_start!=p+1 || __initcall4_start!=p+1 ||
    __initcall5_start!=p+3 || __initcall6_start!=p+6 || __initcall7_start!=p+7)return -1;
 int expect[8]={3,4,2,7,6,1,5,0};
 for(int i=0;i<8;i++)if(p[i]()!=expect[i])return -2;
 if(__con_initcall_end-__con_initcall_start!=1)return -3;
 return __con_initcall_start[0]();
}""")
        obj=unit.with_suffix('.o')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',unit,'-o',obj])
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'levels.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)

    def test_rootfs_initcall_retains_private_function_relocation(self):
        source=self.path/'root.c';obj=source.with_suffix('.o')
        cc=[ROOT/'tools/k3-linux-cc','--k3-object-format=elf-sections','-c',source,'-o',obj]
        attrs='__attribute__((__used__)) __attribute__((section(".initcallrootfs" ".init")))'
        source.write_text('typedef int (*action)(void);'
                          'static int __attribute__((section(".init.text"))) begin(void){return 42;}'
                          'static action boot '+attrs+'=begin;int main(void){return boot();}')
        self.run_tool(cc)
        native=read_object(obj)
        sec=next(s for s in native['sections'] if s['name']=='.initcallrootfs.init')
        self.assertEqual(sec['size'],1)
        self.assertEqual([r['symbol'] for r in native['relocations'] if r['offset']==sec['offset']],['fn_begin'])
        entry=self.path/'entry.s';startup=self.path/'entry.o';image=self.path/'root.k3b'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',startup])
        for base in [1000000,(3**27-1)//2+1000]:
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,startup,obj,'-o',image])
            result=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',result.stdout)
            self.assertIn('r7 = 2000000\n',result.stdout)
        for bad in ['static int boot '+attrs+'=1;',
                    'typedef int (*fn)(void);static fn boot '+attrs+'=0;',
                    'typedef int (*fn)(int);int f(int);static fn boot '+attrs+'=f;',
                    'int x __attribute__((noreturn));']:
            source.write_text(bad)
            self.run_tool(cc,False)
    def test_explicit_data_with_percpu_suffix(self):
        source=self.path/'percpu.c';obj=source.with_suffix('.o')
        cc=[ROOT/'tools/k3-linux-cc','--k3-object-format=elf-sections','-c',source,'-o',obj]
        source.write_text('struct rq; extern __attribute__((section(".data" ""))) __typeof__(struct rq) rq0;'
                          'struct rq {int pinned;}; struct rq rq0; int plain;')
        self.run_tool(cc)
        native=read_object(obj)
        offsets={s['name']:s['offset'] for s in native['symbols']}
        for name,symbol in [('.data','g_rq0'),('.bss','g_plain')]:
            sec=next(s for s in native['sections'] if s['name']==name)
            self.assertEqual((sec['offset'],sec['size']),(offsets[symbol],1))
        for bad in ['int __attribute__((section(".data" ".unknown"))) x;',
                    'int __attribute__((section(".data"))) f(void);',
                    'extern int __attribute__((section(".data"))) x; int __attribute__((section(".init.data"))) x;']:
            source.write_text(bad)
            self.run_tool(cc,False)
    def test_grouped_section_options_preserve_explicit_placements(self):
        source=self.path/'groups.c';obj=source.with_suffix('.o')
        source.write_text("""
int a=1,b=2,c,d;
const int e=3,f=4;
int __attribute__((section(".init.data"))) seed=5;
int __attribute__((section(".init.text"))) initial(void){return seed;}
int __attribute__((section(".ref.text"))) bridge(void){return initial();}
int * __attribute__((section(".ref.data"))) saved = &seed;
int first(void){return a+b+c;}
int second(void){return d+e+f;}
""")
        grouped=['-fno-function-sections','-fno-data-sections']
        cc=[ROOT/'tools/k3-linux-cc','--k3-object-format=elf-sections']
        for flags in (grouped[:1],grouped[1:],grouped):
            self.run_tool([*cc,*flags,'-c',source,'-o',obj])
            native=read_object(obj)
            placement={'.text':['fn_first','fn_second'],'.ref.text':['fn_bridge'],'.data':['g_a','g_b'],
                       '.rodata':['g_e','g_f'],'.bss':['g_c','g_d'],
                       '.init.text':['fn_initial'],'.init.data':['g_seed'],'.ref.data':['g_saved']}
            self.assertCountEqual([s['name'] for s in native['sections']],placement)
            offsets={s['name']:s['offset'] for s in native['symbols']}
            for sec in native['sections']:
                for symbol in placement[sec['name']]:
                    self.assertIn(offsets[symbol],range(sec['offset'],sec['offset']+sec['size']))
        assembly=source.with_suffix('.s')
        self.run_tool([*cc,*grouped,'-S',source,'-o',assembly])
        self.assertCountEqual([line.split()[1] for line in assembly.read_text().splitlines()
                               if line.startswith('.section ')],placement)
        source.write_text('int first(void){asm(".SeCtIoN .init.text");return 1;}')
        for option in grouped:
            obj.write_bytes(b'preserved')
            result=self.run_tool([*cc,option,'-c',source,'-o',obj],False)
            self.assertIn('inline section switch conflicts',result.stderr)
            self.assertEqual(obj.read_bytes(),b'preserved')
        source.write_text('int first(void){return 1;}')
        for option in ('-ffunction-sections','-fdata-sections'):
            self.run_tool([*cc,option,'-c',source,'-o',obj],False)
            self.assertEqual(obj.read_bytes(),b'preserved')

    def test_scoped_once_data_and_initialized_static_storage(self):
        source=self.path/'static.c';obj=source.with_suffix('.o')
        source.write_text("""
int __attribute__((section(".init.data"))) seed=4;
const int bias=2;int value=7;int zero;
int __attribute__((section(".init.text"))) initial(void){return seed;}
static inline __attribute__((always_inline)) int first(void){
 static _Bool __attribute__((section(".data..once"))) done;
 if(done)return 0;
 done=1;
 return 10;
}
int second(void){
 static _Bool done __attribute__((section(".data..once")));
 if(done)return 0;
 done=1;
 return 11;
}
int next(void){static int value=3;return value++;}
int main(void){
 int sum=first()+first()+second()+second()+next()+next();
 return sum+initial()+bias+value+zero+1;
}
""")
        command=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj]
        self.run_tool(command)
        native=read_object(obj)
        self.assertEqual(len(native['sections']),7)
        once=next(s for s in native['sections'] if s['name']=='.data..once')
        self.assertEqual(once['size'],2)
        self.assertRegex(self.run_tool(['readelf','-SW',obj]).stdout,r'\.data\.\.once +PROGBITS .* WA ')
        local=[s for s in native['symbols'] if s['name'].startswith('g_.local.')]
        self.assertEqual(len(local),3)
        self.assertFalse(any(s['global'] for s in local))
        entry=self.path/'start.s';start=entry.with_suffix('.o')
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',start])
        for base in (1000000,3**27//2+1000):
            image=self.path/'run.k3b'
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',base,start,obj,'-o',image])
            run=self.run_tool([VM,'--stack','2000000','-d',image])
            self.assertIn('r0 = 42\n',run.stdout)
            self.assertIn('r7 = 2000000\n',run.stdout)
        for invalid in ['int f(int n){static int x=n;return x;}',
                        'int f(void){static int x;static int x;return x;}',
                        'int f(void){static int x;return x;}int g(void){return x;}']:
            source.write_text(invalid);obj.write_bytes(b'preserve')
            self.run_tool(command,False)
            self.assertEqual(obj.read_bytes(),b'preserve')

    def test_init_text_and_data_survive_relocation(self):
        source=self.path/'init.c'
        obj=self.path/'init.o'
        source.write_text("""
extern int __attribute__((__section__(".init.data"))) seed[];
int seed[1]={39};
int __attribute__((__section__(".init.text"))) __attribute__((__cold__)) init(void);
int init(void){return seed[0];}
int zero;const int one=1;int two=2;
int main(void){return init()+one+two+zero;}
""")
        command=[ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj]
        self.run_tool(command)
        native=read_object(obj)
        self.assertEqual(len(native['sections']),6)
        for symbol,name,flags in [('fn_init','.init.text','AX'),('g_seed','.init.data','WA')]:
            sec=next(s for s in native['sections'] if s['name']==name)
            offset=next(s['offset'] for s in native['symbols'] if s['name']==symbol)
            self.assertTrue(sec['offset']<=offset<sec['offset']+sec['size'])
            self.assertRegex(self.run_tool(['readelf','-SW',obj]).stdout,
                             r'\] '+name.replace('.',r'\.')+r' +PROGBITS .* '+flags+r' ')
        entry=self.path/'entry.s';startup=self.path/'entry.o';image=self.path/'init.k3b'
        entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',startup])
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',3**27//2+1000,startup,obj,'-o',image])
        result=self.run_tool([VM,'--stack','2000000','-d',image])
        self.assertIn('r0 = 42\n',result.stdout)
        for text in ['int __attribute__((section(".init.text"))) x;',
                     'int __attribute__((section(".ref.text"))) x;',
                     'int __attribute__((section(".ref.data"))) f(void){return 1;}',
                     'int __attribute__((section(".ref.data"),section(".data"))) x;',
                     'int __attribute__((section(".ref.text"),section(".init.text"))) f(void){return 1;}',
                     'int f(void) __attribute__((section(".init.data")));',
                     'int __attribute__((section(".unknown"))) x;']:
            source.write_text(text)
            obj.write_bytes(b'preserved')
            self.run_tool(command,False)
            self.assertEqual(obj.read_bytes(),b'preserved')

    def test_invalid_section_metadata_never_publishes(self):
        original=self.compile().read_bytes();h=EH.unpack_from(original);table=h[6];count=h[12]
        changes=[]
        def mutate(index,field,value):
            data=bytearray(original);s=list(SH.unpack_from(data,table+index*SH.size));s[field]=value;SH.pack_into(data,table+index*SH.size,*s);changes.append(bytes(data))
        mutate(1,2,3) # executable text cannot silently become writable data
        mutate(4,1,1) # BSS must retain NOBITS identity
        mutate(4,5,0) # serialization extent must match native cells
        mutate(6,6,0) # symbol string-table link
        mutate(7,7,2) # relocation target section
        mutate(count-2,4,0) # native note bounds/identity
        changes.extend([original[:-1],original+b'junk'])
        bad=self.path/'bad.o';out=self.path/'out.k3b'
        for data in changes:
            bad.write_bytes(data);out.write_bytes(b'preserved')
            self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,bad,'-o',out],False)
            self.assertEqual(out.read_bytes(),b'preserved')
    def test_raw_native_caller_observes_short_parameter_conversion(self):
        source=self.path/'callee.c';obj=self.path/'callee.o'
        source.write_text('int answer(short value){if(value!=-193710244)return -1;return 42;}')
        self.run_tool([ROOT/'tools/k3-linux-cc','-c','--k3-object-format=elf-sections',source,'-o',obj])
        entry=self.path/'entry.s';startup=self.path/'entry.o';image=self.path/'image.k3b'
        entry.write_text('.global _start\n.extern fn_answer\n_start: li r7,#2000000\nli r0,#193710245\ncall fn_answer\nhalt\n')
        self.run_tool([ASM,'-r',entry,'-o',startup])
        self.run_tool([sys.executable,ROOT/'tools/k3ld.py','--assembler',ASM,'--base',4294967296,startup,obj,'-o',image])
        result=self.run_tool([VM,'--stack','2000000','-d',image]);self.assertIn('r0 = 42\n',result.stdout);self.assertIn('r7 = 2000000\n',result.stdout)
    def test_unclassified_external_runtime_rejects_before_publication(self):
        source=self.path/'unit.c';source.write_text('int main(void){return 42;}')
        runtime=self.path/'runtime.s';runtime.write_text('nop\n')
        out=self.path/'unit.s';out.write_bytes(b'preserved')
        self.run_tool([os.environ.get('K3CC',str(ROOT/'build/k3cc')),'--sections','--u32-runtime',runtime,source,'-o',out],False)
        self.assertEqual(out.read_bytes(),b'preserved')
    def test_assembler_rejects_invalid_section_payloads(self):
        source=self.path/'bad.s';out=self.path/'bad.o'
        for text in ['.section .bss\n.word 1\n','.word 0\n.section .data\n.word 0\n',
                     '.section .text\nnop\n.section .data\n.word 0\n.section .text\nnop\n',
                     '.section .unknown\n.word 0\n']:
            source.write_text(text);out.write_bytes(b'preserved')
            self.run_tool([ASM,'-r',source,'-o',out],False);self.assertEqual(out.read_bytes(),b'preserved')
if __name__=='__main__':unittest.main(verbosity=2)
