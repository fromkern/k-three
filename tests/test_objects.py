#!/usr/bin/env python3
"""Execute separately compiled native objects; reject malformed relocations."""
from pathlib import Path
import copy
import importlib.util
import json
import os
import random
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
ASM=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
VM=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
LINK=[sys.executable,str(ROOT/'tools/k3ld.py'),'--assembler',ASM]
R=3**27
MAX=(R-1)//2
spec=importlib.util.spec_from_file_location('k3ld',ROOT/'tools/k3ld.py')
ld=importlib.util.module_from_spec(spec)
spec.loader.exec_module(ld)

class NativeObjects(unittest.TestCase):
    def test_large_final_image_requires_explicit_tool_and_vm_budgets(self):
        # Use existing legal objects. Only the final linked image is larger.
        target=self.assemble('callee','.global answer\nanswer: li r0,#42\n ret\n')
        gap=self.assemble('bank',f'.space {3**12}\n')
        entry=self.assemble('caller','.global _start\n.extern answer\n_start: call answer\n halt\n')
        objects=[target,*([gap]*5),entry]
        output=self.path/'kernel.k3b'
        base=MAX+1000
        command=['--base',str(base),'-o',output,*objects]
        self.run_tool([*LINK,*command],False)
        self.assertFalse(output.exists())
        self.run_tool([*LINK,'--large-image',*command])
        self.run_tool([VM,'-s','100',output],False)
        result=self.run_tool([VM,'--memory-limit',str(128*1024*1024),'-s','100','-d',output])
        self.assertIn('r0 = 42\n',result.stdout)
        self.assertIn('status=halted',result.stdout)
        huge=self.path/'too-large.s'
        huge.write_text(f'.space {ld.LARGE_WORDS}\nhalt\n')
        self.run_tool([ASM,'-b','--large-image',huge,'-o',output],False)
        self.run_tool([ASM,'-r','--large-image',huge,'-o',output],False)

    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='k3-objects-')
        self.path=Path(self.temporary.name)
    def tearDown(self): self.temporary.cleanup()
    def run_tool(self,command,success=True):
        result=subprocess.run(command,capture_output=True,text=True,check=False,timeout=20)
        if success: self.assertEqual(result.returncode,0,(command,result.stdout,result.stderr))
        else: self.assertNotEqual(result.returncode,0,(command,result.stdout,result.stderr))
        return result
    def assemble(self,name,source):
        assembly=self.path/(name+'.s'); obj=self.path/(name+'.k3o')
        assembly.write_text(source)
        self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
        return obj
    def execute(self,objects,base=2**32+3,expected=42):
        image=self.path/'linked.k3b'; mapping=self.path/'linked.json'
        command=LINK+['--base',str(base),'--map',str(mapping),'-o',str(image)]+list(map(str,objects))
        self.run_tool(command)
        first=image.read_bytes()
        self.run_tool(command)
        self.assertEqual(image.read_bytes(),first,'linking must be deterministic')
        header=struct.unpack('<4sHHQQQQ',first[:40])
        self.assertEqual(header[:3],(b'\x7fK3W',3,0))
        metadata=json.loads(mapping.read_text())
        self.assertEqual((header[3],header[4],header[5]),
                         (metadata['entry'],base,metadata['word_count']))
        result=self.run_tool([VM,'--stack','2000000','-d',str(image)])
        self.assertIn(f'r0 = {expected}\n',result.stdout)
        self.assertIn('r7 = 2000000\n',result.stdout)
        return metadata

    def test_weak_set_alias(self):
        main=self.assemble('entry', '.section .text\n.global _start\n.extern selected\n_start: call selected\n halt\n')
        fallback=self.assemble('fallback', '.section .text\n halt\nbase: li r0,#17\n ret\n.weak selected\n.set selected,base\n')
        override=self.assemble('override', '.section .text\n.global selected\nselected: li r0,#42\n ret\n')
        data=ld.read_object(fallback)
        self.assertEqual(data['weak'],['selected'])
        self.assertEqual({s['name']:s['offset'] for s in data['symbols']},{'selected':1,'base':1})
        self.execute([main,fallback],expected=17)
        strong=self.execute([main,override])['exports']['selected']
        for order in ([fallback,override],[override,fallback]):
            mapping=self.execute([main,*order])
            self.assertEqual(mapping['exports']['selected'],strong +
                             (len(data['words']) if order[0]==fallback else 0))
        for directive in ('.set alias,missing', '.set base,base', '.set 1,base'):
            src=self.path/'invalid.s'
            src.write_text('.section .text\nbase: halt\n'+directive+'\n')
            self.run_tool([ASM,'-r',str(src),'-o',str(self.path/'bad.o')],False)

    def test_current_ip_tracks_relocated_instruction(self):
        source=self.path/'ip.c'
        source.write_text('int main(void){return (int)__builtin_k3_current_ip();}')
        asm=source.with_suffix('.s')
        cmd=[CC,'--link-symbols','--stack','2000000',str(source),'-o',str(asm)]
        self.run_tool(cmd)
        obj=self.assemble('ip',asm.read_text())
        for base in (1000000,MAX+1000):
            image=self.path/'ip.k3b';mapping=self.path/'ip.json'
            self.run_tool(LINK+['--base',str(base),'--map',str(mapping),'-o',str(image),str(obj)])
            symbols=json.loads(mapping.read_text())['modules'][0]['symbols']
            address,=[v for k,v in symbols.items() if k.startswith('.Lip')]
            result=self.run_tool([VM,'--stack','2000000','-d',str(image)])
            self.assertIn(f'r0 = {address if address<=MAX else address-R}\n',result.stdout)
        source.write_text('int main(void){return __builtin_k3_current_ip(1);}')
        self.run_tool(cmd,False)

    def test_native_record_returns_across_units(self):
        common="""struct Pair{int x;int y;int *p;};
struct Pair make(int a,int b,int c,int d,int e,int f);
struct Pair fetch(struct Pair *p);
struct Pair mix(struct Pair left,int x,int y,int z,struct Pair right,int w);
int update(struct Pair *p);
"""
        units=[common+"""
struct Pair storage;
struct Pair forward(void){return make(1,2,3,4,5,6);}
int main(void){
 struct Pair a=forward();
 struct Pair b=make(2,4,6,8,10,12);
 if(a.x!=6 || a.y!=15 || b.x!=12 || b.y!=30 || *a.p!=42)return -1;
 if(make(0,0,1,0,0,9).y!=9)return -2;
 struct Pair *remote=&storage;
 remote->x=12;remote->y=30;remote->p=a.p;
 struct Pair c=fetch(remote);
 if(c.p!=a.p)return -3;
 struct Pair mixed=mix(*remote,1,2,3,make(1,2,3,4,5,6),4);
 if(mixed.x!=28 || mixed.y!=45 || mixed.p!=a.p || remote->x!=12)return -4;
 if(update(&b)!=42 || b.x!=12 || b.y!=30)return -5;
 return c.x+c.y;
}""",common+"""
int state=42;
struct Pair make(int a,int b,int c,int d,int e,int f){
 struct Pair r={a+b+c,d+e+f,&state};return r;
}
struct Pair fetch(struct Pair *p){return *p;}
struct Pair mix(struct Pair left,int x,int y,int z,struct Pair right,int w){
 struct Pair *q=&left;
 q->x+=x+y+z+w+right.x;
 left.y+=right.y;
 return left;
}
int sum(struct Pair copy){copy.x+=copy.y;return copy.x;}
int update(struct Pair *p){return sum(*p);}
"""]
        objects=[]
        for i,source in enumerate(units):
            unit=self.path/f'ret{i}.c';unit.write_text(source)
            asm=unit.with_suffix('.s')
            cmd=[CC,'--link-symbols','--stack','2000000',str(unit),'-o',str(asm)]
            if i:cmd.append('--no-startup')
            self.run_tool(cmd)
            objects.append(self.assemble(f'result{i}',asm.read_text()))
        delta=self.execute(objects,1000000)['exports']['g_storage']-1000000
        self.assertEqual(self.execute(objects,MAX-delta)['exports']['g_storage'],MAX)
        self.execute(objects,MAX+1000)
        for bad in ['int x(void){return update(make(1,2,3,4,5,6));}',
                    'int x(struct Pair a,...){return a.x;}',
                    'int v(int x,...);int x(struct Pair a){return v(1,a);}',
                    'struct Pair main(void){struct Pair a;return a;}', 'struct Pair f(void){return 1;}','struct Pair f(int n,...){struct Pair a;return a;}',
                    'struct Pair f(void){}','int f(void){make(1,2,3,4,5,6).x=1;return 0;}']:
            unit.write_text(common+bad);asm.write_text('preserve')
            self.run_tool(cmd,False)
            self.assertEqual(asm.read_text(),'preserve')

    def test_external_arrays_resolve_storage_across_objects(self):
        objects=[]
        for i,source in enumerate([
                'extern int a[],b[];int main(void){return a[1]+b[0];}',
                'extern int a[];int a[2]={1,40};int b[1]={2};extern int b[];'
                '_Static_assert(sizeof(b)==1,"complete bound retained");']):
            unit=self.path/f'array{i}.c'
            unit.write_text(source)
            asm=unit.with_suffix('.s')
            cmd=[CC,'--link-symbols','--stack','2000000',str(unit),'-o',str(asm)]
            if i:cmd.append('--no-startup')
            self.run_tool(cmd)
            objects.append(self.assemble(f'part{i}',asm.read_text()))
        self.execute(objects,MAX+1000)
        for invalid in ['extern int a[];int n=sizeof(a);','extern int a[];char a[3];',
                        'extern int a[2];int a[3];','extern int a[2][];','extern int a[]={1};']:
            unit.write_text(invalid)
            asm.write_text('preserve')
            self.run_tool(cmd,False)
            self.assertEqual(asm.read_text(),'preserve')

    def test_separate_c_units_and_private_runtime_symbols(self):
        sources={
          'main':'int left(int x); int right(int x); int main(){return left(180)+right(132);}',
          'left':'int *left_text="L"; int left(int x){if(left_text[0]!=76)return -900;return x/9;}',
          'right':'int *right_text="R"; int five(int a,int b,int c,int d,int e){return a+b+c+d+e;} int right(int x){if(right_text[0]!=82)return -900;return five(x/6,1,2,3,4)-10;}'}
        objects=[]
        for name,text in sources.items():
            source=self.path/(name+'.c'); source.write_text(text)
            assembly=self.path/(name+'.s'); obj=self.path/(name+'.k3o')
            command=[CC,'--link-symbols','--stack','2000000',str(source),'-o',str(assembly)]
            if name!='main': command.append('--no-startup')
            self.run_tool(command)
            self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
            objects.append(obj)
        count=sum(len(json.loads(path.read_text())['words']) for path in objects)
        for base in (0,2**32+3,MAX-500,R-count-1):
            with self.subTest(base=base): self.execute(objects,base)
        # Each division/string helper belongs to its object, not the export map.
        for obj in objects[1:]:
            symbols={s['name']:s['global'] for s in json.loads(obj.read_text())['symbols']}
            self.assertFalse(symbols['__k3_divmod'])
            self.assertFalse(symbols['__str_0'])
    def test_index_helper_preserves_signed_integer_overflow(self):
        source=self.path/'signed-overflow.c'
        source.write_text('int values[1];int main(){int n=3812798742493;'
                          'if(values[0]!=0)return 0;return n+1;}')
        assembly=source.with_suffix('.s'); image=source.with_suffix('.k3b')
        self.run_tool([CC,str(source),'-o',str(assembly)])
        self.run_tool([ASM,str(assembly),'-o',str(image)])
        result=self.run_tool([VM,'-d',str(image)],success=False)
        self.assertEqual(result.returncode,2)
        self.assertIn('reason=overflow',result.stdout)
    def test_indirect_calls_local_names_and_data_relocations(self):
        entry=self.assemble('entry','''.global _start
.extern target_pointer
_start:
 li r7,#2000000
 li r1,target_pointer
 load r2,[r1]
 call r2
 halt
.same: .word 0
''')
        pointer=self.assemble('pointer','''.global target_pointer
.extern answer
target_pointer: .word answer
.same: .word 123
''')
        answer=self.assemble('answer','''.global answer
answer: ldi r0,#42
 ret
.same: .word 456
''')
        self.execute([entry,pointer,answer],MAX-10)
    def test_separately_linked_binary64_protocol_component(self):
        consumer=self.path/'protocol.c'
        consumer.write_text('''#include <k3/u64.h>
int record[8]={42,0,0,0,0,0,0,128};
int main(){
 int value[2]; int encoded[8];
 if(k3t_u64_load_octets(record,0,value)==0) return -1;
 if(value[0]!=42 || value[1]!=2147483648) return -2;
 if(k3t_u64_store_octets(value[0],value[1],encoded,1)==0) return -3;
 if(encoded[0]!=128 || encoded[7]!=42) return -4;
 if(k3t_u64_sub(value[0],value[1],0,2147483648,value)==0 || value[1]!=0) return -5;
 return value[0];
}
''')
        objects=[]
        for index,source in enumerate([consumer,ROOT/'linux/native/lib/page.c',ROOT/'linux/native/lib/u64.c']):
            assembly=self.path/f'protocol-{index}.s'; obj=assembly.with_suffix('.k3o')
            command=[sys.executable,str(ROOT/'tools/k3native.py'),str(source),'--compiler',CC,
                     '--link-symbols','--stack','2000000','-o',str(assembly)]
            if index: command.append('--library')
            if index==2: command+=['--u32-runtime',str(ROOT/'runtime/u32.s')]
            self.run_tool(command)
            self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
            objects.append(obj)
        self.execute(objects)
    def test_external_relative_branch_and_alignment(self):
        entry=self.assemble('entry','''.global _start
.extern answer
.align 9
_start: li r7,#2000000
 ldi r0,#0
 brz r0,answer
 halt
''')
        answer=self.assemble('answer','''.global answer
.align 729
answer: ldi r0,#42
 halt
''')
        metadata=self.execute([entry,answer])
        self.assertEqual(metadata['modules'][0]['base']%9,0)
        self.assertEqual(metadata['modules'][1]['base']%729,0)
        self.assertGreater(metadata['entry'],metadata['base'])
    def test_numeric_literals_are_not_relocated(self):
        obj=self.assemble('constant','.global _start\n_start: li r7,#2000000\n li r0,#42\n halt\n.word 12345\n')
        self.assertEqual(json.loads(obj.read_text())['relocations'],[])
        self.execute([obj])
    def test_static_helpers_remain_private_between_c_units(self):
        sources={
          'main':'int left();int right();int main(){return left()+right();}',
          'left':'static int value[1]={20};static int *text="L";static int helper(){if(text[0]!=76)return -1;return value[0];}int left(){return helper();}',
          'right':'static int value=22;static int *text="R";static int helper();int helper(){if(text[0]!=82)return -1;return value;}int right(){return helper();}'}
        objects=[]
        for name,text in sources.items():
            source=self.path/(name+'.c'); source.write_text(text)
            assembly=source.with_suffix('.s'); obj=source.with_suffix('.k3o')
            command=[CC,'--link-symbols','--stack','2000000',str(source),'-o',str(assembly)]
            if name!='main': command.append('--no-startup')
            self.run_tool(command); self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
            objects.append(obj)
        metadata=self.execute(objects)
        self.assertNotIn('fn_helper',metadata['exports'])
        self.assertNotIn('g_value',metadata['exports'])
        self.assertNotIn('g_text',metadata['exports'])
        for obj in objects[1:]:
            helper=next(s for s in json.loads(obj.read_text())['symbols'] if s['name']=='fn_helper')
            self.assertFalse(helper['global'])
            for name in ('g_value','g_text'):
                symbol=next(s for s in json.loads(obj.read_text())['symbols'] if s['name']==name)
                self.assertFalse(symbol['global'])
    def test_native_indexing_across_signed_pointer_cut(self):
        sources={
          'values':('values', '''int values[4]={10,20,30,40};
int *global_pointer;
int main(){
 int *p=&values[3];
 if(values[2]!=30 || p[-2]!=20) return -1;
 p[-2]=21;
 if(++values[1]!=22 || values[2]++!=30) return -2;
 if(--p[-1]!=30 || p[-2]--!=22) return -3;
 global_pointer=&values[0];
 global_pointer[3]+=2;
 if(global_pointer[3]!=42 || values[1]!=21) return -4;
 if(&values[2]!=&p[-1]) return -5;
 return global_pointer[3];
}'''),
          'fields':('record', '''struct Record{int head;int words[4];int tail;};
struct Record record;
int main(){
 record.head=1; record.tail=42;
 record.words[0]=10;record.words[1]=20;record.words[2]=30;record.words[3]=40;
 int *p=&record.words[3];
 if(p[-2]!=20 || record.words[2]!=30) return -1;
 record.words[2]+=1;
 if(p[-1]!=31 || &record.words[0]!=&p[-3]) return -2;
 return record.tail;
}''')}
        for name,(symbol,text) in sources.items():
            with self.subTest(source=name):
                source=self.path/(name+'.c'); source.write_text(text)
                assembly=source.with_suffix('.s'); obj=source.with_suffix('.k3o')
                self.run_tool([CC,'--link-symbols','--stack','2000000',str(source),'-o',str(assembly)])
                self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
                metadata=json.loads(obj.read_text())
                offset=next(s['offset'] for s in metadata['symbols'] if s['name']=='g_'+symbol)
                # The real object straddles MAX, with code and data relocated
                # normally. No host writes or mocked guest loads are used.
                self.execute([obj],MAX-1-offset)
                helper=next(s for s in metadata['symbols'] if s['name']=='__k3_index_addr')
                self.assertFalse(helper['global'])
    def test_typed_external_globals_and_private_callback_targets(self):
        sources={
          'consumer':'''extern int value;extern const int constant;extern int *word_pointer;
extern int (*operation)(int);int configure(void);
int main(void){if(word_pointer!=&value || operation(*word_pointer)!=41)return -2;
 if(configure()!=1)return -1;return operation(value)+constant;}
''',
          'provider':'''static int plus(int n);
int value=40;const int constant=1;int *word_pointer=&value;int (*operation)(int)=plus;
static int plus(int n){return n+1;}
int configure(void){operation=plus;return 1;}
'''}
        objects=[]
        for name,text in sources.items():
            source=self.path/(name+'.c');source.write_text(text)
            assembly=source.with_suffix('.s');obj=source.with_suffix('.k3o')
            command=[CC,'--link-symbols','--stack','2000000',str(source),'-o',str(assembly)]
            if name=='provider':command.append('--no-startup')
            self.run_tool(command);self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
            objects.append(obj)
        for base in (2**32+3,MAX-100):
            with self.subTest(base=base):
                metadata=self.execute(objects,base)
                self.assertNotIn('fn_plus',metadata['exports'])
    def test_index_address_full_range_against_integer_oracle(self):
        encode=lambda address: address if address<=MAX else address-R
        pairs=[(MAX,1),(MAX+1,-1),(0,MAX),(R-1,-MAX),
               (1,MAX),(R-2,-MAX),(MAX+1,MAX),(MAX,-MAX)]
        generator=random.Random(27)
        for _ in range(128):
            address=generator.randrange(R)
            delta=generator.randint(max(-MAX,-address),min(MAX,R-1-address))
            pairs.append((address,delta))
        columns=[','.join(str(encode(a)) for a,d in pairs),
                 ','.join(str(d) for a,d in pairs),
                 ','.join(str(encode(a+d)) for a,d in pairs)]
        source=self.path/'address-oracle.c'
        source.write_text('\n'.join(f'int {name}[{len(pairs)}]={{{values}}};'
                                  for name,values in zip(('bases','deltas','expected'),columns))+'''
int main(){
 int i=0;int *p;
 while(i<'''+str(len(pairs))+'''){
  p=(int *)bases[i];
  if((int)&p[deltas[i]]!=expected[i])return i+100;
  i++;
 }
 return 42;
}
''')
        assembly=source.with_suffix('.s'); obj=source.with_suffix('.k3o')
        self.run_tool([CC,'--link-symbols','--stack','2000000',str(source),'-o',str(assembly)])
        self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
        self.execute([obj])
    def test_static_subobject_addresses_across_units_and_encoding_cut(self):
        sources={
          'consumer':'''struct Pair{int left;int right;};
extern int values[6];extern int *middle;extern int *end;extern int *negative;
extern int matrix[2][3];extern int (*row)[3];extern int *cell;
extern struct Pair pairs[2];extern struct Pair *pair;extern int *member;
extern const char *suffix;extern int *choices[3];
int main(void){
 if(middle!=&values[2] || end-values!=6 || negative!=&values[1])return -1;
 if(*middle!=20 || negative[0]!=10 || end[-1]!=50)return -2;
 if(row!=&matrix[1] || row[0][2]!=42 || cell!=&matrix[1][2])return -3;
 pair->right=42;if(member!=&pairs[1].right || *member!=42)return -4;
 if(choices[0]!=&values[4] || choices[1]!=&values[1] || choices[2]!=0)return -5;
 if(suffix[0]!=52 || suffix[1]!=50 || suffix[2]!=0)return -6;
 return *cell;}
''',
          'provider':'''struct Pair{int left;int right;};
int values[6]={0,10,20,30,40,50};int *middle=2+values;
int *end=&values[6];int *negative=(values+4)-3;
int matrix[2][3];int (*row)[3]=&matrix[1];int *cell=&matrix[1][2];
struct Pair pairs[2];struct Pair *pair=pairs+1;int *member=&pairs[1].right;
const char *suffix="prefix42"+6;
int *choices[3]={1 ? values+4 : values+2,values+1,0};
int configure(void){*cell=42;return 0;}
'''}
        # Invoke the provider's real store before checking zero-initialized data.
        sources['consumer']=sources['consumer'].replace('int main(void){',
            'int configure(void);int main(void){configure();')
        objects=[]
        for name,text in sources.items():
            source=self.path/(name+'.c');source.write_text(text)
            assembly=source.with_suffix('.s');obj=source.with_suffix('.k3o')
            command=[CC,'--link-symbols','--stack','2000000',str(source),'-o',str(assembly)]
            if name=='provider':command.append('--no-startup')
            self.run_tool(command);self.run_tool([ASM,'-r',str(assembly),'-o',str(obj)])
            objects.append(obj)
        provider=json.loads(objects[1].read_text())
        offset=next(x['offset'] for x in provider['symbols'] if x['name']=='g_values')
        consumer_words=len(json.loads(objects[0].read_text())['words'])
        for base in (2**32+3,MAX-2-consumer_words-offset):
            with self.subTest(base=base):self.execute(objects,base)
        relocations=provider['relocations']
        self.assertTrue(any(r['symbol']=='g_pairs' and r['addend']==3 for r in relocations))
        self.assertTrue(any(r['symbol']=='g_matrix' and r['addend']==5 for r in relocations))
    def test_abs27_addends_against_logical_address_oracle(self):
        name='a'*63
        source='.global _start\n_start: li r7,#2000000\n li r0,#42\n halt\n'
        source+=name+': .word 0\n'
        deltas=[-MAX,-729,-1,0,1,729,MAX]
        source+=''.join(f'.word {name}{delta:+d}\n' for delta in deltas)
        obj=self.assemble('addends',source)
        data=json.loads(obj.read_text())
        offset=next(x['offset'] for x in data['symbols'] if x['name']==name)
        self.assertEqual([r['addend'] for r in data['relocations']],deltas)
        for base in (MAX-offset,MAX+1-offset):
            valid=[r for r in data['relocations'] if 0<=base+offset+r['addend']<R]
            if len(valid)!=len(data['relocations']):
                with self.assertRaisesRegex(ValueError,'namespace'):ld.link([data],base,'_start')
            candidate=copy.deepcopy(data);candidate['relocations']=valid
            words,entry,metadata=ld.link([candidate],base,'_start')
            for record in valid:
                address=base+offset+record['addend']
                self.assertEqual(words[record['offset']],address if address<=MAX else address-R)
        # Full object links at the unique center where both extreme addends fit.
        self.execute([obj],MAX-offset)
        assembly=self.path/'addends.s';image=self.path/'absolute.k3b'
        self.run_tool([ASM,'--base',str(MAX-offset),'-b',str(assembly),'-o',str(image)])
        absolute=image.read_bytes()
        linked=self.path/'comparison.k3b'
        self.run_tool(LINK+['--base',str(MAX-offset),'-o',str(linked),str(obj)])
        self.assertEqual(absolute,linked.read_bytes())
    def test_external_addends_and_negative_object_placeholders(self):
        entry=self.assemble('caller','''.global _start
.extern answer
.extern data
_start: li r7,#2000000
 li r1,data-1
 load r0,[r1]
 call answer+1
 halt
local: .word local-1
''')
        provider=self.assemble('callee','''.global answer
.global data
answer: halt
 addi r0,#1
 ret
.word 41
data: .word 0
''')
        for base in (1000000,MAX-10):self.execute([entry,provider],base)
        # A local symbol at offset zero with -1 is valid in a relocatable object;
        # reject it only if its assigned final logical address underflows.
        negative=self.assemble('negative','.global _start\n_start: li r7,#2000000\n li r0,#42\n halt\n.word _start-1\n')
        self.execute([negative],1000000)
        output=self.path/'preserved.k3b';output.write_bytes(b'preserved')
        self.run_tool(LINK+['-o',str(output),str(negative)],False)
        self.assertEqual(output.read_bytes(),b'preserved')
    def test_invalid_static_address_expressions_preserve_output(self):
        invalid=[
          'int a[2];int n=1;int *p=a+n;',
          'int a;int *q=&a;int *p=q;',
          'int a[2];int *p=(int *)(unsigned char)&a[1];',
          f'int a[2];int *p=a+{R-1}UL;',
          f'int a[2][3];int (*p)[3]=a+{MAX};',
          f'int *p=(int *)-1+1;',
          'int *p=(int *)0-1;',
          'int a[2];int *p=(int *)(a-a);',
        ]
        for text in invalid:
            with self.subTest(source=text):
                source=self.path/'invalid.c';output=self.path/'preserved.s'
                source.write_text(text+'int main(void){return 0;}');output.write_text('preserved')
                result=self.run_tool([CC,str(source),'-o',str(output)],False)
                self.assertIn('error:',result.stderr)
                self.assertEqual(output.read_text(),'preserved')
        for suffix in ('++1','+-1','-+1','+1junk','+3812798742494','+999999999999999999999999'):
            source=self.path/'invalid.s';output=self.path/'preserved.k3o'
            source.write_text('.extern target\n.word target'+suffix+'\n');output.write_text('preserved')
            self.run_tool([ASM,'-r',str(source),'-o',str(output)],False)
            self.assertEqual(output.read_text(),'preserved')
    def test_assembler_rejections_preserve_existing_object(self):
        bad_sources=['.global missing\n halt\n','.extern bad-name\n halt\n',
                     '.align 2\n halt\n','li r0,missing\n','call missing\n',
                     '.extern okay\n brz r0,missing\n','bad-name: halt\n']
        for source in bad_sources:
            with self.subTest(source=source):
                assembly=self.path/'bad.s'; assembly.write_text(source)
                output=self.path/'protected.k3o'; output.write_text('preserved')
                self.run_tool([ASM,'-r',str(assembly),'-o',str(output)],False)
                self.assertEqual(output.read_text(),'preserved')
    def test_link_failure_preserves_existing_image(self):
        undefined=self.assemble('undefined','.global _start\n.extern missing\n_start: call missing\n halt\n')
        duplicate=self.assemble('duplicate','.global _start\n_start: halt\n')
        other=self.assemble('other','.global _start\n_start: halt\n')
        for objects,base in [([undefined],0),([duplicate,other],0),([duplicate,other],R-1)]:
            with self.subTest(objects=objects,base=base):
                image=self.path/'protected.k3b'; image.write_bytes(b'preserved')
                self.run_tool(LINK+['--base',str(base),'-o',str(image)]+list(map(str,objects)),False)
                self.assertEqual(image.read_bytes(),b'preserved')
        # Assembler failures after relocation also preserve the existing image.
        image=self.path/'protected.k3b'
        self.run_tool(LINK+['--assembler','/nonexistent/k3asm','-o',str(image),str(duplicate)],False)
        self.assertEqual(image.read_bytes(),b'preserved')
    def test_malformed_object_fields_and_relocations(self):
        good=self.assemble('good','.global _start\n.extern target\n_start: brz r0,target\n halt\n')
        original=json.loads(good.read_text())
        changes=[('format','ELF'),('version',True),('version',2),('word_trits',9),
                 ('alignment',0),('alignment',2),('words',[True]),('words',[MAX+1]),
                 ('symbols',[{'name':'x','offset':3,'global':True}]),
                 ('symbols',[{'name':'x','offset':0,'global':1}]),
                 ('symbols',[{'name':'x','offset':0,'global':False}]*2),
                 ('unexpected',1)]
        relocation=original['relocations'][0]
        for field,value in [('offset',2),('offset',True),('type','ELF'),('symbol','bad-name'),
                            ('addend',False),('type','BASE27')]:
            bad=copy.deepcopy(relocation); bad[field]=value
            changes.append(('relocations',[bad]))
        changes.extend([('relocations',[relocation,relocation]),('words',[0,0])])
        for key,value in changes:
            with self.subTest(key=key,value=value):
                bad=copy.deepcopy(original); bad[key]=value
                path=self.path/'bad.k3o'; path.write_text(json.dumps(bad))
                with self.assertRaises(ValueError): ld.read_object(path)
        duplicate=self.path/'duplicate-json.k3o'
        duplicate.write_text('{"format":"K3O","format":"K3O"}')
        with self.assertRaises(ValueError): ld.read_object(duplicate)
    def test_relocation_range_and_capacity_checks(self):
        entry=self.assemble('entry','.global _start\n.extern answer\n_start: brz r0,answer\n halt\n')
        target=self.assemble('answer','.global answer\nanswer: halt\n')
        objects=[ld.read_object(entry),ld.read_object(target)]
        objects[0]['relocations'][0]['addend']=3**17
        with self.assertRaisesRegex(ValueError,'REL17 displacement'): ld.link(objects,0,'_start')
        objects[0]['relocations'][0]['type']='ABS27'
        objects[0]['relocations'][0]['addend']=-1000
        with self.assertRaisesRegex(ValueError,'namespace'): ld.link(objects,0,'_start')
        with self.assertRaisesRegex(ValueError,'namespace'): ld.link(objects,R-1,'_start')
        big=ld.read_object(target); big['words']=[0]*ld.WORDS
        with self.assertRaisesRegex(ValueError,'capacity'): ld.link([big,big],0,'answer')
    def test_oversize_diagnostics_count_later_aligned_objects(self):
        obj=ld.read_object(self.assemble('small','.global answer\nanswer: halt\n'))
        big=dict(obj,words=[0]*ld.WORDS)
        aligned=dict(obj,alignment=27)
        info={'placed_cells':0}
        with self.assertRaisesRegex(ValueError,'capacity'):
            ld.link([big,obj,aligned],0,'answer',footprint=info)
        self.assertEqual(info['required_cells'],ld.WORDS+28)
        self.assertEqual(info['capacity_cells'],ld.WORDS)
        self.assertEqual(info['input_cells'],ld.WORDS+2)
        self.assertEqual(info['padding_cells'],26)
        self.assertEqual(info['pooled_savings_cells'],0)
        self.assertEqual(info['stack_growth_cells'],0)
        self.assertEqual(info['excess_cells'],28)
        self.assertEqual([r['required_cells'] for r in info['contributions']],[ld.WORDS,1,27])
        self.assertEqual(info['contributions'][2]['padding_cells'],26)
        self.assertNotIn('placed_cells',info)
    def test_large_image_capacity_and_full_width_placement(self):
        # Keep every format/tool at the same declared bound, without weakening
        # the over-capacity rejection test above.
        import re
        header=(ROOT/'core/image.h').read_text()
        self.assertEqual(int(re.search(r'#define K3_IMAGE_MAX_WORDS (\d+)',header)[1]),ld.WORDS)
        sys.path.insert(0,str(ROOT/'tools'))
        import k3elf
        self.assertEqual(k3elf.MAX_WORDS,ld.WORDS)
        padding=self.assemble('padding','.space 65536\n')
        entry=self.assemble('large-entry','.global _start\n_start: li r0,#42\n halt\n')
        # Entry itself is beyond the former image capacity, not merely padding
        # following a small executable. Both natural address halves execute.
        for base in [1000000,MAX+1000]:
            metadata=self.execute([padding,entry],base)
            self.assertGreater(metadata['word_count'],65536)
            self.assertEqual(metadata['entry'],base+65536)
        large=ld.read_object(padding)
        self.assertEqual(k3elf.decode(k3elf.encode(large))['words'],large['words'])

    def test_full_image_crosses_old_limit_with_backward_call(self):
        target=self.assemble('far-target','.global answer\nanswer: li r0,#42\n ret\n')
        start=self.assemble('far-start','.global _start\n.extern answer\n_start: call answer\n halt\n')
        gap=ld.WORDS-sum(len(ld.read_object(obj)['words']) for obj in (target,start))
        self.assertGreater(gap,3**12)
        padding=self.assemble('gap',f'.space {gap}\n')
        base=MAX+1000
        meta=self.execute([target,padding,start],base)
        self.assertEqual(meta['word_count'],ld.WORDS)
        self.assertEqual(meta['entry'],base+gap+len(ld.read_object(target)['words']))
        over=self.path/'over.s'
        over.write_text(f'.space {ld.WORDS}\nhalt\n')
        self.run_tool([ASM,'-b',str(over),'-o',str(self.path/'over.k3b')],False)

    def test_output_input_collision_is_rejected(self):
        obj=self.assemble('entry','.global _start\n_start: halt\n')
        original=obj.read_bytes()
        self.run_tool(LINK+['-o',str(obj),str(obj)],False)
        self.assertEqual(obj.read_bytes(),original)
        self.run_tool(LINK+['-o',str(self.path/'out.k3b'),'--map',str(obj),str(obj)],False)
        self.assertEqual(obj.read_bytes(),original)

if __name__=='__main__': unittest.main(verbosity=2)
