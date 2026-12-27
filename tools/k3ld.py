#!/usr/bin/env python3
"""Link native K3O v1 words/relocations into a version-3 executable image."""
from pathlib import Path
from bisect import bisect_right
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parent))
from k3elf_sections import INITCALLS, INITCALL_LEVELS, SCHED_CLASSES, PROPERTIES, linux_notes

ROOT=Path(__file__).resolve().parents[1]
R=3**27
MAX=(R-1)//2
LARGE_WORDS=3**14 # opt-in final image only
WORDS=2302911 # 13 * 3**11; bounded tool storage, matching core/image.h
NAME=re.compile(r'[A-Za-z_.$][A-Za-z0-9_.$]{0,62}\Z',re.ASCII)

def require(condition,message):
    if not condition: raise ValueError(message)

def integer(value,low,high):
    return type(value) is int and low<=value<=high

def unique_object(pairs):
    result={}
    for key,value in pairs:
        require(key not in result,'duplicate JSON field: '+key)
        result[key]=value
    return result

def fields(value,expected):
    require(type(value) is dict and set(value)==set(expected),'invalid object fields')

def symbol_name(value):
    return type(value) is str and NAME.fullmatch(value) is not None

def read_object(path):
    path=Path(path)
    require(path.is_file(),'object input must be a regular file')
    require(path.stat().st_size<=32*1024*1024,'object JSON exceeds 32 MiB')
    with path.open('rb') as stream:magic=stream.read(4)
    if magic==b'\x7fELF':
        from k3elf import decode
        with path.open('rb') as stream:obj=decode(stream.read(32*1024*1024+1))
    else:
        with path.open(encoding='utf-8') as stream:
            obj=json.load(stream,object_pairs_hook=unique_object)
    return validate_object(obj)

def validate_object(obj):
    version=obj.get('version') if type(obj) is dict else None
    fields(obj,('format','version','word_trits','alignment','words','symbols','relocations')+ (('sections',) if version==2 else ()) + (('weak',) if version==2 and 'weak' in obj else ()))
    require(obj['format']=='K3O' and type(obj['version']) is int and obj['version'] in (1,2) and
            type(obj['word_trits']) is int and obj['word_trits']==27,'unsupported object format/architecture')
    alignment=obj['alignment']
    require(integer(alignment,1,R),'invalid object alignment')
    factor=alignment
    while factor>1 and factor%3==0: factor//=3
    require(factor==1,'object alignment must be a power of three')
    words=obj['words']
    require(type(words) is list and len(words)<=WORDS and
            all(integer(word,-MAX,MAX) for word in words),'invalid word payload')
    symbols=obj['symbols']
    require(type(symbols) is list and len(symbols)<=WORDS,'invalid symbol table')
    names=set()
    for symbol in symbols:
        fields(symbol,('name','offset','global'))
        require(symbol_name(symbol['name']) and symbol['name'] not in names,'invalid/duplicate local symbol')
        names.add(symbol['name'])
        require(integer(symbol['offset'],0,len(words)) and type(symbol['global']) is bool,'invalid symbol metadata')
    relocations=obj['relocations']
    require(type(relocations) is list and len(relocations)<=WORDS*2,'invalid relocation table')
    offsets=set()
    for relocation in relocations:
        fields(relocation,('offset','type','symbol','addend'))
        offset=relocation['offset']
        require(integer(offset,0,len(words)-1) and offset not in offsets,'invalid/duplicate relocation offset')
        offsets.add(offset)
        kind=relocation['type']
        require(type(kind) is str and kind in ('ABS27','BASE27','REL17','WRAP27'),'unknown relocation type')
        require(integer(relocation['addend'],-MAX,MAX),'invalid relocation addend')
        require(relocation['symbol']=='' if kind=='BASE27' else symbol_name(relocation['symbol']),
                'invalid relocation symbol')
        if kind=='REL17': require((words[offset]+40)%81 in (18,19,20,21),'REL17 site is not a branch')
    if version==2:
        sections=obj['sections'];require(type(sections) is list and 1<=len(sections)<=len(PROPERTIES),'invalid native sections')
        position=0;seen=set()
        for section in sections:
            fields(section,('name','offset','size'));name=section['name']
            require(type(name) is str and name in PROPERTIES and name not in seen,'invalid/repeated native section')
            seen.add(name)
            require(integer(section['offset'],position,position) and integer(section['size'],0,len(words)-position),'invalid section word extent')
            position+=section['size']
            if name=='.bss':
                require(not any(words[section['offset']:position]),'nonzero .bss word')
                require(not any(section['offset']<=r['offset']<position for r in relocations),'relocation in .bss')
        require(position==len(words),'sections do not cover object')
        if 'weak' in obj:
            weak=obj['weak']
            require(type(weak) is list and 0<len(weak)<=WORDS and all(symbol_name(x) for x in weak),
                    'invalid weak symbol list')
            eligible={s['name'] for s in symbols if s['global']} | ({r['symbol'] for r in relocations}-names)
            require(len(set(weak))==len(weak) and set(weak)<=eligible,'invalid weak symbol binding')
    return obj

def encode_address(address):
    require(0<=address<R,'relocated address exceeds architectural namespace')
    return address if address<=MAX else address-R

# Same geometry as arch/k3/include/asm/thread_info.h. The section must
# be last so padding does not invalidate any intra-object displacement.
THREAD_WORDS=3**8
def initial_stack(obj):
    sections=obj.get('sections',())
    for section in sections:
        if section['name']!='.data..init_thread_info':continue
        # Pooled literals move out before the stack is extended in place.
        tail=sections[sections.index(section)+1:]
        require(all(s['name'] in (PRIVATE,LITERALS,*RUNTIME_SETS) for s in tail) and section['size']==4,
                'invalid initial thread layout')
        require(any(s['name']=='g_init_thread_info' and s['global'] and
                    s['offset']==section['offset'] for s in obj['symbols'])
                and 'g_init_thread_info' not in obj.get('weak',()),
                'initial thread section lacks a strong thread_info definition')
        return section
    return None

TEXT_SETS=('.cpuidle.text','.softirqentry.text','.sched.text','.noinstr.text')

PRIVATE='.k3.private'
LITERALS='.k3.literals'
UWORD='.k3.uword'
ARITH='.k3.arith'
RUNTIME_SETS=(UWORD,ARITH)

def collect_runtime(obj,start,end,pool,interned):
    """Fold only complete private code with identical local relocation targets."""
    labels={s['name']:s['offset'] for s in obj['symbols']
            if start<=s['offset']<end and not s['global']}
    code=obj['words'][start:end]
    refs=[]
    for r in obj['relocations']:
        if not start<=r['offset']<end: continue
        site=r['offset']-start
        kind=r['type']
        if kind=='BASE27':
            dest=r['addend']
        else:
            require(r['symbol'] in labels,'external arithmetic runtime reference')
            dest=labels[r['symbol']]+r['addend']
        require(start<=dest<end,'arithmetic runtime target out of range')
        # Only the displacement field is rewritten in a relative branch.
        code[site]=(code[site]+(3**10-1)//2)%(3**10)-(3**10-1)//2 if kind=='REL17' else 0
        refs.append((site,kind,dest-start))
    key=(tuple(code),tuple(sorted(refs)))
    if key not in interned:
        interned[key]=len(pool)
        pool.extend(obj['words'][start:end])
    return interned[key]

class PrivateLayout:
    """Map input coordinates to individually placed private C functions."""
    def __init__(self, starts):
        self.starts=starts
        self.positions=[]

    def __getitem__(self,offset):
        index=bisect_right(self.starts,offset)-1
        return self.positions[index]+offset-self.starts[index]


def collect_private(obj,start,end,pool,interned,spans):
    """Share direct-call bodies only when all rewritten operands agree.

    .k3.private is a compiler contract: fn_ labels delimit whole functions,
    intra-function branches stay local, and every cross-body edge relocates.
    Keep address-taken functions distinct, even if their bytes match. Reject
    folding (not linking) on unknown dependencies such as file-local state.
    """
    labels={s['name']:s['offset'] for s in obj['symbols']}
    functions=sorted((off,name) for name,off in labels.items()
                     if start<=off<end and name.startswith('fn_'))
    starts=[off for off,_ in functions]
    require(starts and starts[0]==start and len(set(starts))==len(starts),
            'invalid private function boundaries')
    layout=PrivateLayout(starts)
    unique=set()
    edges=[[] for _ in starts]
    for r in obj['relocations']:
        site=r['offset']
        name=r['symbol']
        kind=r['type']
        dest=labels.get(name)
        owner=bisect_right(starts,site)-1 if start<=site<end else None
        if owner is not None:
            edges[owner].append(r)
        if dest is not None and start<=dest<end:
            target=bisect_right(starts,dest)-1
            if kind=='REL17' and not r['addend']:
                continue
            # Compiler-generated continuation addresses move with the code.
            # An exposed IP (.Lip), callback or data reference must not alias.
            if target!=owner or not re.fullmatch(r'\.L[0-9]+',name) or r['addend']:
                unique.add(target)
    runtime={name:(a,b,pos) for a,b,name,pos in spans if name in RUNTIME_SETS}
    weak=set(obj.get('weak',()))
    for index,(first,label) in enumerate(functions):
        last=starts[index+1] if index+1<len(starts) else end
        code=obj['words'][first:last]
        refs=[]
        for r in edges[index]:
            site=r['offset']-first
            kind=r['type']
            name=r['symbol']
            addend=r['addend']
            dest=labels.get(name)
            if kind=='BASE27':
                if not first<=addend<last:
                    unique.add(index)
                    break
                ref=('self',addend-first)
            elif dest is None:
                ref=('external',name,name in weak,addend)
            elif first<=dest<last:
                ref=('self',dest-first+addend)
            elif start<=dest<first and kind=='REL17':
                ref=('private',layout[dest]+addend)
            else:
                for section,(a,b,pos) in runtime.items():
                    if a<=dest<b:
                        ref=(section,pos+dest-a+addend)
                        break
                else:
                    unique.add(index)
                    break
            code[site]=(code[site]+(3**10-1)//2)%(3**10)-(3**10-1)//2 if kind=='REL17' else 0
            refs.append((site,kind,ref))
        key=(label,tuple(code),tuple(sorted(refs)))
        if index in unique or key not in interned:
            position=len(pool)
            if index not in unique:
                interned[key]=position
            pool.extend(obj['words'][first:last])
        else:
            position=interned[key]
        layout.positions.append(position)
    return layout

def collect_literals(obj,start,end,pool,interned):
    """Use symbol extents, including embedded zero cells and the terminator."""
    labels=sorted((s['offset'],s['name']) for s in obj['symbols'] if start<=s['offset']<end)
    require(labels and labels[0][0]==start,'unlabelled literal storage')
    require(not any(start<=r['offset']<end for r in obj['relocations']),'relocation in literal storage')
    offsets={}
    for i,(first,label) in enumerate(labels):
        last=labels[i+1][0] if i+1<len(labels) else end
        require(re.fullmatch(r'__str_[0-9]+',label) and first<last and obj['words'][last-1]==0,
                'invalid literal record')
        record=tuple(obj['words'][first:last])
        if record not in interned:
            interned[record]=len(pool)
            pool.extend(record)
        offsets[first]=interned[record]
    return offsets

def linker_sets():
    # Collected linker sets are a contiguous suffix in each input. Keep
    # original coordinates until final addresses for all sets are known.
    layouts={PRIVATE:(1,None,None),LITERALS:(1,None,None),UWORD:(1,None,None),ARITH:(1,None,None),
             '.cpuidle.text':(1,'g___cpuidle_text_start','g___cpuidle_text_end'),
             '.softirqentry.text':(1,'g___softirqentry_text_start','g___softirqentry_text_end'),
             '.sched.text':(1,'g___sched_text_start','g___sched_text_end'),
             '.noinstr.text':(1,'g___noinstr_text_start','g___noinstr_text_end'),
             '.k3.linux.notes':(1,'g___start_notes','g___stop_notes'),
             '__ex_table':(2,'g___start___ex_table','g___stop___ex_table'),
             '__param':(7,'g___start___param','g___stop___param'),
             '.init.setup':(3,'g___setup_start','g___setup_end')}
    layouts['.con_initcall.init']=(1,'g___con_initcall_start','g___con_initcall_end')
    for name,level in zip(INITCALLS,INITCALL_LEVELS):
        begin='g___initcall_start' if level=='early' else (
            'g___initcall'+level+'_start' if level.isdigit() else None)
        layouts[name]=(1,begin,'g___initcall_end' if name==INITCALLS[-1] else None)
    for name in SCHED_CLASSES:
        layouts[name]=(1,'g___sched_class_highest' if name==SCHED_CLASSES[0] else None,
                       'g___sched_class_lowest' if name==SCHED_CLASSES[-1] else None)
    return layouts

STACK_SECTION='.data..init_thread_info'
LIFETIME_SECTIONS=(STACK_SECTION,'.data','.ref.data','.data..once','.bss','.modinfo','.rodata','.init.text','.init.rodata','.init.data')
KERNEL_BOUNDS={'g___init_begin','g___init_end','g___start_rodata','g___end_rodata',
               'g__stext','g__etext','g__sdata','g__edata','g___bss_start','g___bss_stop',
               'g__sinittext','g__einittext'}
PAGE_CELLS=729

def kernel_layout(objects):
    return any(r['symbol'] in KERNEL_BOUNDS for obj in objects for r in obj['relocations'])

def active_sets(payloads,kernel=False):
    if kernel:
        # Resident code and read-only records precede the reclaimable pages.
        layouts=linker_sets()
        for name in (PRIVATE,*RUNTIME_SETS,*TEXT_SETS):
            if payloads.get(name): yield name,layouts[name]
        yield 'rodata.prefix',(1,'g__etext',None)
        yield '.rodata',(1,'g___start_rodata',None)
        yield LITERALS,layouts[LITERALS]
        yield '.modinfo',(1,None,None)
        for name in (*SCHED_CLASSES,'.k3.linux.notes','__param','__ex_table'):
            if payloads.get(name) or name=='__ex_table' or (name in SCHED_CLASSES and
                                                           any(payloads.get(k) for k in SCHED_CLASSES)):
                yield name,layouts[name]
        yield 'data.prefix',(1,'g___end_rodata',None)
        yield STACK_SECTION,(1,'g__sdata',None)
        yield '.data',(1,None,None)
        yield '.ref.data',(1,None,None)
        yield '.data..once',(1,None,'g__edata')
        yield 'init.prefix',(1,None,'g___init_begin')
        yield '.init.text',(1,'g__sinittext','g__einittext')
        yield '.init.rodata',(1,None,None)
        yield '.init.setup',layouts['.init.setup']
        yield '.init.data',(1,None,None)
        for name in ('.con_initcall.init',*INITCALLS):
            yield name,layouts[name]
        yield 'init.suffix',(1,None,'g___init_end')
        yield '.bss',(1,'g___bss_start','g___bss_stop')
        return
    has_classes=any(payloads.get(name) for name in SCHED_CLASSES)
    has_initcalls=any(payloads.get(name) for name in INITCALLS)
    for name,layout in linker_sets().items():
        # Empty levels share the next boundary, as in the kernel script.
        if payloads.get(name) or (has_classes and name in SCHED_CLASSES) or (has_initcalls and name in INITCALLS):
            yield name,layout

def plan_sections(objects,base,footprint,capacity=WORDS):
    """Place aligned inputs and shared sets before allocating image storage.

    For a diagnostic request keep counting after the first capacity error.
    An oversized plan is never materialized or passed to relocation.
    """
    placed=0
    plan=[]
    layouts=linker_sets()
    payloads={name:[] for name in layouts}
    kernel=kernel_layout(objects)
    if kernel:
        payloads.update({name:[] for name in LIFETIME_SECTIONS})
    literals={}
    private={}
    runtimes={name:{} for name in RUNTIME_SETS}
    collected=0
    contributions=[]
    for obj in objects:
        collected_before=collected
        stack=initial_stack(obj)
        end=len(obj['words'])
        spans=[]
        # /sys/kernel/notes is an ELF octet stream, not the private T27
        # build record. Keep the original in place for native references.
        notes = linux_notes(obj) if obj.get('sections') else b''
        payloads['.k3.linux.notes'].extend(notes)
        collected += len(notes)
        for section in reversed(obj.get('sections',())):
            name=section['name']
            if name not in layouts or name=='.k3.linux.notes':continue
            if name in TEXT_SETS:
                require(all(later in TEXT_SETS and TEXT_SETS.index(later)>TEXT_SETS.index(name)
                            for _,_,later,_ in spans),'invalid trailing text set order')
            size=section['size']
            require(section['offset']+size==end and size and not size%layouts[name][0],
                    'expected complete trailing records in '+name)
            start=section['offset']
            before=len(payloads[name])
            if name in SCHED_CLASSES:
                require(not before and all(not payloads[k] or len(payloads[k])==size for k in SCHED_CLASSES),
                        'duplicate or unequal scheduler class record')
                public=[(s['name'],s['offset']) for s in obj['symbols']
                        if s['global'] and start<=s['offset']<end]
                require(public==[('g_'+name[2:],start)],'invalid scheduler class definition')
            if name in RUNTIME_SETS:
                position=collect_runtime(obj,start,end,payloads[name],runtimes[name])
            elif name==PRIVATE:
                position=collect_private(obj,start,end,payloads[name],private,spans)
            elif name==LITERALS:
                position=collect_literals(obj,start,end,payloads[name],literals)
            else:
                position=before
                payloads[name].extend(obj['words'][start:end])
            spans.append((start,end,name,position))
            collected+=len(payloads[name])-before
            end=start
        if spans:
            require(all(not sym['global'] for sym in obj['symbols']
                        for first,last,name,_ in spans
                        if name not in TEXT_SETS and name not in SCHED_CLASSES and first<=sym['offset']<last),
                    'linker set records must be private')
        # Keep offsets in the input coordinate system until relocation.
        # A None span denotes a retained fragment of the compacted module.
        if kernel and any(sec['name'] in LIFETIME_SECTIONS for sec in obj.get('sections',())):
            require(obj['alignment']==1,'cannot split an over-aligned kernel object')
            retained=0
            for sec in obj['sections']:
                first,size,name=sec['offset'],sec['size'],sec['name']
                if first>=end or not size:continue
                if name in LIFETIME_SECTIONS:
                    spans.append((first,first+size,name,len(payloads[name])))
                    payloads[name].extend(obj['words'][first:first+size])
                    collected+=size
                else:
                    spans.append((first,first+size,None,retained))
                    retained+=size
            end=retained
        pos=base+placed
        padding=(-pos)%obj['alignment']
        if stack and not kernel:
            if obj['alignment']<=THREAD_WORDS:
                padding=(-pos-stack['offset'])%THREAD_WORDS
            require((pos+padding)%obj['alignment']==0 and
                    (pos+padding+stack['offset'])%THREAD_WORDS==0,
                    'incompatible initial stack and object alignment')
        placed+=padding+end
        if stack:
            placed+=THREAD_WORDS-stack['size']
        if footprint is None:
            require(placed+collected<=capacity,'linked image exceeds tool word capacity')
        else:
            # Charge shared records to their first input in link order.
            # This measures layout cost, not savings from removing an input.
            unique=collected-collected_before
            growth=THREAD_WORDS-stack['size'] if stack else 0
            contributions.append(dict(input_cells=len(obj['words']),
                                      pooled_savings_cells=len(obj['words'])-end-unique+len(notes),
                                      note_octets=len(notes),
                                      padding_cells=padding,stack_growth_cells=growth,
                                      required_cells=end+unique+padding+growth))
        require(base+placed+collected<=R,'linked image exceeds architectural namespace')
        plan.append((stack,end,spans,padding))
    page_padding=0
    if kernel:
        # The initial thread_info is the bottom of a full, aligned stack.
        stack=payloads[STACK_SECTION]
        if stack:
            require(len(stack)==4,'multiple initial stacks')
            stack.extend([0]*(THREAD_WORDS-len(stack)))
        cursor=base+sum(end+padding for _,end,_,padding in plan)
        for name,_ in active_sets(payloads,True):
            if name.endswith(('.prefix','.suffix')):
                alignment=THREAD_WORDS if name=='data.prefix' and stack else PAGE_CELLS
                pad=(-cursor)%alignment
                payloads[name]=[0]*pad
                page_padding+=pad
            cursor+=len(payloads[name])
        require(cursor==base+placed+collected+page_padding,'inconsistent kernel layout')
        require(cursor<R,'kernel image exceeds architectural namespace')
        if contributions:
            contributions[-1]['padding_cells']+=page_padding
            contributions[-1]['required_cells']+=page_padding
    total=placed+collected+page_padding
    if footprint is not None:
        # Attribute every cell before relocation, even on an oversized plan.
        # The object's initial thread_info already occupies part of the stack.
        raw=sum(len(obj['words']) for obj in objects)
        padding_cells=page_padding+sum(item[3] for item in plan)
        stack_cells=sum(THREAD_WORDS-stack['size'] for stack,_,_,_ in plan if stack)
        saved=sum(last-first for _,_,spans,_ in plan for first,last,name,_ in spans if name is not None)-collected
        note_cells=len(payloads['.k3.linux.notes'])
        saved+=note_cells
        require(raw+padding_cells+stack_cells+note_cells-saved==total,'inconsistent image accounting')
        require(sum(row['required_cells'] for row in contributions)==total,
                'inconsistent per-input accounting')
        footprint['contributions']=contributions
        footprint.update(required_cells=total,capacity_cells=capacity,
                         input_cells=raw,note_octets=note_cells,padding_cells=padding_cells,stack_growth_cells=stack_cells,
                         pooled_savings_cells=saved,excess_cells=max(0,total-capacity),
                         private_cells=len(payloads[PRIVATE]),
                         private_savings_cells=sum(last-first for _,_,spans,_ in plan
                             for first,last,name,_ in spans if name==PRIVATE)-len(payloads[PRIVATE]),
                         literal_cells=len(payloads[LITERALS]),distinct_literals=len(literals),
                         runtime_cells=sum(len(payloads[key]) for key in RUNTIME_SETS),
                         distinct_runtimes=sum(len(pool) for pool in runtimes.values()))
    require(total<=capacity,'linked image exceeds tool word capacity')
    return plan,payloads

def link(objects,base,entry,*,footprint=None,large_image=False):
    # A diagnostic consumer can inspect capacity even if relocation fails.
    # Only return a map or an image after every reference is resolved.
    if footprint is not None: footprint.clear()
    require(integer(base,0,R-1),'invalid image base')
    require(1<=len(objects)<=1024,'expected 1..1024 input objects')
    words=[]
    modules=[]
    exports={}
    weak_exports=set()
    capacity=LARGE_WORDS if large_image else WORDS
    plan,payloads=plan_sections(objects,base,footprint,capacity)
    kernel=kernel_layout(objects)
    if kernel:exports['g__stext']=base
    moves=[]
    for obj,(stack,end,spans,padding) in zip(objects,plan):
        moves.append(spans)
        words.extend([0]*padding)
        module_base=base+len(words)
        local={}
        weak=set(obj.get('weak',()))
        for symbol in obj['symbols']:
            address=module_base+symbol['offset']
            require(address<R,'symbol exceeds architectural namespace')
            local[symbol['name']]=address
            if symbol['global']:
                name=symbol['name']
                if name in weak:
                    if name in exports:continue
                    weak_exports.add(name)
                else:
                    require(name not in exports or name in weak_exports,'duplicate export: '+name)
                    weak_exports.discard(name)
                exports[name]=address
                for first,last,section,position in spans:
                    # An exported end label is valid one past the final
                    # record. Match the local relocation rule below, or a
                    # second module sees the old, unsplit address instead.
                    if first<=symbol['offset']<last or symbol['offset']==last==len(obj['words']):
                        require(section not in (PRIVATE,LITERALS), 'cannot export a pooled storage boundary')
                        offset=position+symbol['offset']-first
                        exports[name]=module_base+offset if section is None else (section,offset)
                        break
        modules.append((module_base,local))
        if any(section is None for _,_,section,_ in spans):
            for first,last,section,_ in spans:
                if section is None: words.extend(obj['words'][first:last])
        else:
            words.extend(obj['words'][:end])
        if stack and kernel:
            for name in ('g_init_stack','g_init_thread_union','g___start_init_stack','g___end_init_stack'):
                require(name not in exports,'duplicate export: '+name)
                exports[name]=(STACK_SECTION,THREAD_WORDS if name=='g___end_init_stack' else 0)
        elif stack:
            low=module_base+stack['offset']
            high=low+THREAD_WORDS
            require(high<R and high-base<=capacity,'initial stack exceeds image capacity')
            words.extend([0]*(THREAD_WORDS-stack['size']))
            for name,value in [('g_init_stack',low),('g_init_thread_union',low),
                               ('g___start_init_stack',low),('g___end_init_stack',high)]:
                require(name not in exports,'duplicate export: '+name)
                exports[name]=value
    origins={}
    for name,layout in active_sets(payloads,kernel):
        records=payloads[name]
        require(len(words)+len(records)<=capacity and base+len(words)+len(records)<R,
                'linker set exceeds image capacity')
        origins[name]=base+len(words)
        words.extend(records)
        for symbol,address in zip(layout[1:],(origins[name],base+len(words))):
            if symbol is None:continue
            require(symbol not in exports,'duplicate export: '+symbol)
            exports[symbol]=address
    for name,value in exports.items():
        if isinstance(value,tuple):
            section,offset=value
            exports[name]=origins[section]+offset
    if footprint is not None:
        footprint['placed_cells']=len(words)
    require(words,'cannot link an empty executable')
    require(entry in exports,'entry symbol is not exported: '+entry)
    start=exports[entry]
    if kernel and entry=='start': require(start==base,'kernel entry must be first')
    require(base<=start<base+len(words),'entry symbol is outside payload')
    for obj,(module_base,local),spans in zip(objects,modules,moves):
        def relocated(offset):
            for first,last,section,position in spans:
                if first<=offset<last or offset==last==len(obj['words']):
                    if section is None:return module_base+position+offset-first
                    if section==PRIVATE:return origins[section]+position[offset]
                    if section==LITERALS:
                        require(offset in position,'literal reference must use a record symbol and addend')
                        return origins[section]+position[offset]
                    return origins[section]+position+offset-first
            return module_base+offset
        if spans:
            for symbol in obj['symbols']:
                local[symbol['name']]=relocated(symbol['offset'])
        weak=set(obj.get('weak',()))
        for relocation in obj['relocations']:
            kind=relocation['type']
            name=relocation['symbol']
            if kind=='BASE27':
                target=relocated(relocation['addend'])-relocation['addend']
            elif name in weak: target=exports.get(name,0)
            else:
                require(name in local or name in exports,'undefined symbol: '+name)
                target=local[name] if name in local else exports[name]
            target+=relocation['addend']
            if kind=='WRAP27':target%=R
            require(0<=target<R,'relocated target exceeds architectural namespace')
            site=relocated(relocation['offset'])
            if kind=='REL17' and spans:
                require(not any(first<=relocation['offset']<last and section not in (None,'.init.text',PRIVATE,*TEXT_SETS,*RUNTIME_SETS)
                                for first,last,section,_ in spans),'branch inside linker set')
            index=site-base
            if kind=='REL17':
                require(site+1<R,'branch continuation exceeds architectural namespace')
                displacement=target-(site+1)
                require(-(3**17-1)//2<=displacement<=(3**17-1)//2,'REL17 displacement out of range')
                low=(words[index]+(3**10-1)//2)%(3**10)-(3**10-1)//2
                words[index]=low+displacement*(3**10)
            else: words[index]=encode_address(target)
    return words,start,{'format':'K3-link-map','version':1,'base':base,'entry':start,
                        'word_count':len(words),'exports':exports,
                        'modules':[{'base':address,'symbols':symbols} for address,symbols in modules]}

def write_payload(source,words):
    # .space emits real zero cells. Avoid millions of assembly lines for
    # linker alignment and NOBITS payloads while preserving every offset.
    zeros=0
    with source.open('w',encoding='ascii') as stream:
        for word in words:
            if word==0:
                zeros+=1
                continue
            if zeros:
                stream.write(f'.space {zeros}\n')
                zeros=0
            stream.write(f'.word {word}\n')
        if zeros:
            stream.write(f'.space {zeros}\n')

def main():
    if sys.argv[1:]==['-v']:
        print('K3 linker 0.1.0');return 0
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version',action='version',version='K3 linker 0.1.0')
    parser.add_argument('objects',nargs='+',type=Path)
    parser.add_argument('-o','--output',required=True,type=Path)
    parser.add_argument('--base',type=lambda value:int(value,0),default=0)
    parser.add_argument('--entry',default='_start',help='exported entry symbol')
    parser.add_argument('--map',type=Path)
    parser.add_argument('--large-image',action='store_true',help='allow up to 3^14 cells in a final image for a 128 MiB VM')
    parser.add_argument('--assembler',default=os.environ.get('K3ASM',str(ROOT/'build/k3asm')))
    args=parser.parse_args()
    try:
        require(len(args.objects)<=1024,'too many input objects')
        inputs={path.resolve() for path in args.objects}
        require(args.output.resolve() not in inputs,'output cannot replace an input object')
        require(not args.output.exists() or args.output.is_file(),'output must be a regular file')
        if args.map:
            require(args.map.resolve() not in inputs and args.map.resolve()!=args.output.resolve(),
                    'link map cannot replace an input or the executable')
            require(not args.map.exists() or args.map.is_file(),'link map must be a regular file')
        words,entry,metadata=link([read_object(path) for path in args.objects],args.base,args.entry,large_image=args.large_image)
        with tempfile.TemporaryDirectory(dir=args.output.parent,prefix='.k3ld-') as directory:
            scratch=Path(directory)
            source=scratch/'linked.s'; image=scratch/'linked.k3b'
            write_payload(source,words)
            result=subprocess.run([args.assembler,*(['--large-image'] if args.large_image else []),'--base',str(args.base),'--entry',str(entry),
                                   '-b',str(source),'-o',str(image)],check=False)
            if result.returncode: return result.returncode
            # Prepare the optional map before publishing either output.
            map_temporary=None
            if args.map:
                with tempfile.NamedTemporaryFile(dir=args.map.parent,prefix='.k3map-',delete=False) as stream:
                    map_temporary=Path(stream.name)
                    try:
                        stream.write((json.dumps(metadata,sort_keys=True,indent=2)+'\n').encode())
                    except BaseException:
                        map_temporary.unlink(missing_ok=True)
                        raise
            try:
                os.replace(image,args.output)
                if args.map: os.replace(map_temporary,args.map)
            finally:
                if map_temporary: map_temporary.unlink(missing_ok=True)
    except (OSError,ValueError,RecursionError) as error:
        print('k3ld: '+str(error),file=sys.stderr)
        return 1
    return 0

if __name__=='__main__': sys.exit(main())
