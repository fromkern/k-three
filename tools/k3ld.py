#!/usr/bin/env python3
"""Link native K3O v1 words/relocations into a version-3 executable image."""
from pathlib import Path
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
R=3**27
MAX=(R-1)//2
WORDS=531441 # 3**12; bounded tool storage, matching core/image.h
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
        sections=obj['sections'];require(type(sections) is list and 1<=len(sections)<=11,'invalid native sections')
        position=0;seen=set()
        for section in sections:
            fields(section,('name','offset','size'));name=section['name']
            require(type(name) is str and name in ('.text','.rodata','.data','.bss','.init.text','.init.data','.data..once','.initcallrootfs.init','.data..init_thread_info','.init.rodata','.init.setup') and name not in seen,'invalid/repeated native section')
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
        require(section is sections[-1] and section['size']==4,
                'invalid initial thread layout')
        require(any(s['name']=='g_init_thread_info' and s['global'] and
                    s['offset']==section['offset'] for s in obj['symbols'])
                and 'g_init_thread_info' not in obj.get('weak',()),
                'initial thread section lacks a strong thread_info definition')
        return section
    return None

def link(objects,base,entry):
    require(integer(base,0,R-1),'invalid image base')
    require(1<=len(objects)<=1024,'expected 1..1024 input objects')
    words=[]
    modules=[]
    exports={}
    weak_exports=set()
    setup_tables=[]
    setup_words=[]
    for obj in objects:
        stack=initial_stack(obj)
        setup=next((sec for sec in obj.get('sections',()) if sec['name']=='.init.setup'),None)
        end=len(obj['words'])
        if setup:
            end=setup['offset']
            require(setup is obj['sections'][-1] and setup['size'] and not setup['size']%3,
                    'expected complete trailing three-cell setup records')
            require(all(not sym['global'] for sym in obj['symbols'] if sym['offset']>=end),
                    'setup records must be private')
        setup_tables.append((end,len(setup_words)))
        setup_words.extend(obj['words'][end:])
        pos=base+len(words)
        padding=(-pos)%obj['alignment']
        if stack:
            if obj['alignment']<=THREAD_WORDS:
                padding=(-pos-stack['offset'])%THREAD_WORDS
            require((pos+padding)%obj['alignment']==0 and
                    (pos+padding+stack['offset'])%THREAD_WORDS==0,
                    'incompatible initial stack and object alignment')
        require(len(words)+padding+end+len(setup_words)<=WORDS,'linked image exceeds tool word capacity')
        require(base+len(words)+padding+end+len(setup_words)<=R,'linked image exceeds architectural namespace')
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
        modules.append((module_base,local))
        words.extend(obj['words'][:end])
        if stack:
            low=module_base+stack['offset']
            high=low+THREAD_WORDS
            require(high<R and high-base<=WORDS,'initial stack exceeds image capacity')
            words.extend([0]*(THREAD_WORDS-stack['size']))
            for name,value in [('g_init_stack',low),('g_init_thread_union',low),
                               ('g___start_init_stack',low),('g___end_init_stack',high)]:
                require(name not in exports,'duplicate export: '+name)
                exports[name]=value
    # Collect the private parameter records in input order. Their offsets
    # are no longer module-relative, including relocations inside records.
    setup_base=base+len(words)
    if setup_words:
        require(len(words)+len(setup_words)<=WORDS and setup_base+len(setup_words)<R,
                'setup table exceeds image capacity')
        words.extend(setup_words)
        for name,address in [('g___setup_start',setup_base),('g___setup_end',base+len(words))]:
            require(name not in exports,'duplicate export: '+name)
            exports[name]=address
    require(words,'cannot link an empty executable')
    require(entry in exports,'entry symbol is not exported: '+entry)
    start=exports[entry]
    require(base<=start<base+len(words),'entry symbol is outside payload')
    for obj,(module_base,local),(end,table) in zip(objects,modules,setup_tables):
        moved=end<len(obj['words'])
        if moved:
            for symbol in obj['symbols']:
                if symbol['offset']>=end:
                    local[symbol['name']]=setup_base+table+symbol['offset']-end
        weak=set(obj.get('weak',()))
        for relocation in obj['relocations']:
            kind=relocation['type']
            name=relocation['symbol']
            if kind=='BASE27':
                target=module_base
                if moved and end<=relocation['addend']<=len(obj['words']):
                    target=setup_base+table-end
            elif name in weak: target=exports.get(name,0)
            else:
                require(name in local or name in exports,'undefined symbol: '+name)
                target=local[name] if name in local else exports[name]
            target+=relocation['addend']
            if kind=='WRAP27':target%=R
            require(0<=target<R,'relocated target exceeds architectural namespace')
            site=module_base+relocation['offset']
            if moved and relocation['offset']>=end:
                require(kind!='REL17','branch inside setup table')
                site=setup_base+table+relocation['offset']-end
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
        words,entry,metadata=link([read_object(path) for path in args.objects],args.base,args.entry)
        with tempfile.TemporaryDirectory(dir=args.output.parent,prefix='.k3ld-') as directory:
            scratch=Path(directory)
            source=scratch/'linked.s'; image=scratch/'linked.k3b'
            source.write_text(''.join(f'.word {word}\n' for word in words))
            result=subprocess.run([args.assembler,'--base',str(args.base),'--entry',str(entry),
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
