#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""ELF64 transport for native T27 relocatable words, symbols and relocations.

EM_NONE plus a mandatory K3 ABI note prevents masquerading as another ISA.
ELF octet offsets describe serialization only; native addends stay word counts.
Version 2 adds native sections; neither version establishes a Linux module ABI.
"""
from pathlib import Path
import argparse
import os
import re
import struct
import sys
import tempfile

EH=struct.Struct('<16sHHIQQQIHHHHHH')
SH=struct.Struct('<IIQQQQIIQQ')
SYM=struct.Struct('<IBBHQQ')
RELA=struct.Struct('<QQq')
R=3**27
MAX=(R-1)//2
MAX_WORDS=1594323 # bounded tool storage, matching core/image.h
LIMIT=32*1024*1024
FLAGS=0x4b330001
ABI=b't27-word-v1\0'
KINDS={'ABS27':1,'BASE27':2,'REL17':3,'WRAP27':4}
NAME=re.compile(r'[A-Za-z_.$][A-Za-z0-9_.$]{0,62}\Z',re.ASCII)
NAMES=['','.k3.words','.strtab','.symtab','.rela.k3.words','.note.k3.abi','.shstrtab']

def need(condition,message):
    if not condition:raise ValueError('K3 ELF: '+message)

def align(value,boundary=8):return (value+boundary-1)//boundary*boundary

def encode(obj):
    if obj.get("version")==2:
        from k3elf_sections import encode as encode_sections
        return encode_sections(obj)
    # Callers validate K3O semantic limits before encoding.
    strings=bytearray(b'\0')
    def string(name):
        offset=len(strings);strings.extend(name.encode('ascii')+b'\0');return offset
    symbols=[SYM.pack(0,0,0,0,0,0),SYM.pack(0,3,0,1,0,0)]
    indices={}
    ordered=[s for s in obj['symbols'] if not s['global']]+[s for s in obj['symbols'] if s['global']]
    local_count=2+sum(not s['global'] for s in ordered)
    for symbol in ordered:
        indices[symbol['name']]=len(symbols)
        symbols.append(SYM.pack(string(symbol['name']),16 if symbol['global'] else 0,0,1,symbol['offset']*8,0))
    for relocation in obj['relocations']:
        name=relocation['symbol']
        if name and name not in indices:
            indices[name]=len(symbols);symbols.append(SYM.pack(string(name),16,0,0,0,0))
    relocs=[]
    for relocation in obj['relocations']:
        index=1 if relocation['type']=='BASE27' else indices[relocation['symbol']]
        relocs.append(RELA.pack(relocation['offset']*8,(index<<32)|KINDS[relocation['type']],relocation['addend']))
    descriptor=struct.pack('<IIIQ',1,27,8,obj['alignment'])+ABI
    note=struct.pack('<III',3,len(descriptor),1)+b'K3\0\0'+descriptor
    note+=b'\0'*((-len(note))%4)
    section_names=bytearray(b'\0');name_offsets=[0]
    for name in NAMES[1:]:name_offsets.append(len(section_names));section_names.extend(name.encode()+b'\0')
    contents=[b'',b''.join(struct.pack('<q',word) for word in obj['words']),bytes(strings),
              b''.join(symbols),b''.join(relocs),note,bytes(section_names)]
    payload=bytearray(b'\0'*EH.size);headers=[b'\0'*SH.size]
    for index in range(1,7):
        payload.extend(b'\0'*(align(len(payload))-len(payload)));offset=len(payload);data=contents[index];payload.extend(data)
        kind={3:2,4:4,5:7}.get(index,3 if index in (2,6) else 1)
        headers.append(SH.pack(name_offsets[index],kind,0,0,offset,len(data),2 if index==3 else 3 if index==4 else 0,
                               local_count if index==3 else 1 if index==4 else 0,8 if index in (1,3,4) else 4 if index==5 else 1,
                               SYM.size if index==3 else RELA.size if index==4 else 8 if index==1 else 0))
    payload.extend(b'\0'*(align(len(payload))-len(payload)));table=len(payload);payload.extend(b''.join(headers))
    ident=b'\x7fELF\x02\x01\x01'+b'\0'*9
    payload[:EH.size]=EH.pack(ident,1,0,1,0,0,table,FLAGS,EH.size,0,0,SH.size,7,6)
    need(len(payload)<=LIMIT,'object exceeds transport capacity');return bytes(payload)

def decode(data):
    need(EH.size<=len(data)<=LIMIT,'invalid file size')
    if EH.unpack_from(data)[7]==0x4b330002:
        from k3elf_sections import decode as decode_sections
        return decode_sections(data)
    header=EH.unpack_from(data)
    ident,kind,machine,version,entry,phoff,shoff,flags,ehsize,phsize,phnum,shsize,shnum,shstr=header
    need(ident==b'\x7fELF\x02\x01\x01'+b'\0'*9 and kind==1 and machine==0 and version==1 and flags==FLAGS,'wrong native transport identity')
    need((entry,phoff,ehsize,phsize,phnum,shsize,shnum,shstr)==(0,0,EH.size,0,0,SH.size,7,6),'invalid header layout')
    need(shoff>=EH.size and shoff+7*SH.size==len(data) and shoff%8==0,'invalid section table')
    sections=[SH.unpack_from(data,shoff+i*SH.size) for i in range(7)]
    need(sections[0]==(0,)*10,'invalid null section')
    ranges=[]
    for section in sections[1:]:
        name,typ,sflags,address,offset,size,link,info,boundary,entsize=section
        need(sflags==0 and address==0 and boundary in (1,4,8),'unsupported section properties')
        need(EH.size<=offset<=shoff and size<=shoff-offset and offset%boundary==0,'section outside payload')
        if size:ranges.append((offset,offset+size))
    ranges.sort()
    need(all(first[1]<=second[0] for first,second in zip(ranges,ranges[1:])),'overlapping sections')
    def content(index):
        section=sections[index];return data[section[4]:section[4]+section[5]]
    def cstring(table,offset):
        need(0<=offset<len(table),'string offset outside table');end=table.find(b'\0',offset,min(len(table),offset+65))
        need(end>=0,'unterminated string')
        try:return table[offset:end].decode('ascii')
        except UnicodeDecodeError:raise ValueError('K3 ELF: non-ASCII symbol/section name') from None
    names=content(6)
    need([cstring(names,s[0]) for s in sections]==NAMES,'unexpected section names')
    expected=[None,(1,0,0,8,8),(3,0,0,1,0),(2,2,None,8,24),(4,3,1,8,24),(7,0,0,4,0),(3,0,0,1,0)]
    for index in range(1,7):
        typ,link,info,boundary,entsize=expected[index];s=sections[index]
        need((s[1],s[6],s[8],s[9])==(typ,link,boundary,entsize) and (info is None or s[7]==info),'invalid section linkage/type')
    note=content(5);need(len(note)>=16+20+len(ABI),'short ABI note')
    need(note[:16]==struct.pack('<III',3,20+len(ABI),1)+b'K3\0\0','wrong ABI note')
    v,trits,octets,alignment=struct.unpack_from('<IIIQ',note,16)
    expected_note=struct.pack('<III',3,20+len(ABI),1)+b'K3\0\0'+struct.pack('<IIIQ',1,27,8,alignment)+ABI
    expected_note+=b'\0'*((-len(expected_note))%4)
    need(note==expected_note and (v,trits,octets)==(1,27,8),'invalid ABI descriptor')
    need(1<=alignment<=R,'invalid native alignment')
    factor=alignment
    while factor>1 and factor%3==0:factor//=3
    need(factor==1,'native alignment is not a power of three')
    word_bytes=content(1);need(len(word_bytes)%8==0 and len(word_bytes)//8<=MAX_WORDS,'invalid word section')
    words=[record[0] for record in struct.iter_unpack('<q',word_bytes)]
    need(all(-MAX<=word<=MAX for word in words),'word outside 27-trit range')
    table=content(3);need(len(table)%24==0 and 2<=len(table)//24<=196610,'invalid symbol table size')
    records=list(SYM.iter_unpack(table));need(records[0]==(0,0,0,0,0,0) and records[1]==(0,3,0,1,0,0),'invalid reserved symbols')
    first_global=sections[3][7];need(2<=first_global<=len(records),'invalid local symbol boundary')
    symbols=[];symbol_names={};seen=set();strings=content(2)
    need(strings.startswith(b'\0') and strings.endswith(b'\0'),'invalid symbol string table')
    for index,(offset,info,other,section,value,size) in enumerate(records[2:],2):
        name=cstring(strings,offset)
        need(NAME.fullmatch(name) and name not in seen and other==0 and size==0 and info in (0,16),'invalid/duplicate symbol')
        need((index<first_global)==(info==0),'invalid symbol binding order');seen.add(name);symbol_names[index]=name
        if section==0:need(info==16 and value==0,'invalid undefined symbol')
        else:
            need(section==1 and value%8==0 and value//8<=len(words),'invalid defined symbol offset')
            symbols.append({'name':name,'offset':value//8,'global':info==16})
    relocs=content(4);need(len(relocs)%24==0 and len(relocs)//24<=131072,'invalid relocation table size')
    relocations=[];used=set();kinds={value:key for key,value in KINDS.items()}
    for offset,info,addend in RELA.iter_unpack(relocs):
        symbol=info>>32;typ=info&0xffffffff
        need(typ in kinds and offset%8==0 and offset//8<len(words) and offset not in used,'invalid relocation site/type')
        need(-MAX<=addend<=MAX,'addend outside native word range');used.add(offset)
        need(symbol==1 if typ==2 else symbol in symbol_names,'invalid relocation symbol')
        relocations.append({'offset':offset//8,'type':kinds[typ],'symbol':'' if typ==2 else symbol_names[symbol],'addend':addend})
    return {'format':'K3O','version':1,'word_trits':27,'alignment':alignment,'words':words,'symbols':symbols,'relocations':relocations}

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('source',type=Path);parser.add_argument('-o',required=True,type=Path)
    args=parser.parse_args()
    try:
        from k3ld import read_object
        need(args.source.resolve()!=args.o.resolve(),'output cannot replace source')
        data=encode(read_object(args.source));temporary=None
        try:
            with tempfile.NamedTemporaryFile(dir=args.o.parent,prefix='.k3elf-',delete=False) as stream:
                temporary=Path(stream.name);stream.write(data)
            os.replace(temporary,args.o)
        finally:
            if temporary:temporary.unlink(missing_ok=True)
        return 0
    except (OSError,ValueError) as error:print(str(error),file=sys.stderr);return 1

if __name__=='__main__':sys.exit(main())
