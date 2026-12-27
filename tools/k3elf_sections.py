#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Version-2 native ELF transport: actual sections, explicit cell/octet units.

Section order preserves native object offsets; this is not a module ABI or
section-regrouping linker. Canonical re-encoding validates every ELF field.
"""
import struct
from k3elf import EH,SH,SYM,RELA,ABI,KINDS,LIMIT,MAX_WORDS,need,align
FLAGS=0x4b330002
PROPERTIES={'__ex_table':(1,2),'.text':(1,6),'.rodata':(1,2),'.data':(1,3),'.bss':(8,3),
            '.head.text':(1,6),'.ref.data':(1,3),'.ref.text':(1,6),'.init.text':(1,6),'.init.data':(1,3),'.data..once':(1,3),
            '.data..init_thread_info':(1,3),'.init.rodata':(1,2),'.init.setup':(1,3),
            '__param':(1,2),'.k3.linux.notes':(1,2),'.modinfo':(1,2),'.k3.private':(1,6),'.k3.literals':(1,2),'.k3.uword':(1,6),'.k3.arith':(1,6),'.cpuidle.text':(1,6),'.softirqentry.text':(1,6),'.sched.text':(1,6),'.noinstr.text':(1,6)}

INITCALL_LEVELS=('early','0','1','1s','2','2s','3','3s','4','4s','5','5s','rootfs','6','6s','7','7s')
INITCALLS=tuple('.initcall'+level+'.init' for level in INITCALL_LEVELS)
SCHED_CLASSES=tuple('__'+name+'_sched_class' for name in ('stop','dl','rt','fair','ext','idle'))
PROPERTIES.update({name:(1,2) for name in SCHED_CLASSES})
PROPERTIES.update({name:(1,3) for name in (*INITCALLS,'.con_initcall.init')})

def section_for(obj,offset):
    for i,s in enumerate(obj['sections']):
        if s['offset']<=offset<s['offset']+s['size']:return i
    need(offset==len(obj['words']),'symbol outside native sections')
    return len(obj['sections'])-1

def linux_notes(obj):
    """Project the native build record onto the ELF octet boundary."""
    for section in obj['sections']:
        if section['name']!='.k3.linux.notes':continue
        start=section['offset'];end=start+section['size']
        need(not any(start<=r['offset']<end for r in obj['relocations']),
             'relocation in Linux notes')
        cells=obj['words'][start:end]
        need(len(cells)>=4 and cells[:2]==[0x100,0x101] and cells[2] in (0,1)
             and cells[-1]==0 and all(0<c<=255 for c in cells[3:-1]),'invalid Linux build notes')
        def record(kind,desc):
            return (struct.pack('<III',6,len(desc),kind)+b'Linux\0\0\0'+desc+
                    b'\0'*(-len(desc)%4))
        return record(cells[0],bytes(cells[3:]))+record(cells[1],struct.pack('<I',cells[2]))
    return b''

def encode(obj):
    from k3ld import validate_object
    validate_object(obj);need(obj['version']==2,'expected sectioned native object')
    secs=obj['sections'];n=len(secs);strindex=n+1;symindex=n+2;noteindex=2*n+3;shstrindex=2*n+4
    strings=bytearray(b'\0')
    def string(name):
        at=len(strings);strings.extend(name.encode('ascii')+b'\0');return at
    syms=[SYM.pack(0,0,0,0,0,0)]+[SYM.pack(0,3,0,i+1,0,0) for i in range(n)]
    weak=set(obj.get('weak',()))
    indices={};ordered=sorted(obj['symbols'],key=lambda s:s['global'])
    locals_count=1+n+sum(not s['global'] for s in ordered)
    for s in ordered:
        i=section_for(obj,s['offset']);indices[s['name']]=len(syms)
        syms.append(SYM.pack(string(s['name']),32 if s['name'] in weak else 16 if s['global'] else 0,0,i+1,(s['offset']-secs[i]['offset'])*8,0))
    rels=[[] for _ in secs]
    for r in obj['relocations']:
        name=r['symbol']
        if name and name not in indices:
            indices[name]=len(syms);syms.append(SYM.pack(string(name),32 if name in weak else 16,0,0,0,0))
        i=section_for(obj,r['offset']);symbol=1 if r['type']=='BASE27' else indices[name]
        rels[i].append(RELA.pack((r['offset']-secs[i]['offset'])*8,(symbol<<32)|KINDS[r['type']],r['addend']))
    need(len(syms)<=65536+n+1,'sectioned ELF symbol capacity exceeded')
    desc=struct.pack('<IIIQ',2,27,8,obj['alignment'])+ABI+struct.pack('<I',n)
    desc+=b''.join(struct.pack('<QQ',s['offset'],s['size']) for s in secs)
    note=struct.pack('<III',3,len(desc),2)+b'K3\0\0'+desc;note+=b'\0'*(-len(note)%4)
    names=['']+[s['name'] for s in secs]+['.strtab','.symtab']+['.rela'+s['name'] for s in secs]+['.note.k3.abi','.shstrtab']
    linux=linux_notes(obj)
    if linux:
        names.insert(noteindex,'.note.Linux')
        shstrindex+=1
    namebytes=bytearray(b'\0');nameoffsets=[0]
    for name in names[1:]:nameoffsets.append(len(namebytes));namebytes.extend(name.encode('ascii')+b'\0')
    contents=[b'']+[b'' if s['name']=='.bss' else b''.join(struct.pack('<q',w) for w in obj['words'][s['offset']:s['offset']+s['size']]) for s in secs]
    contents += [bytes(strings),b''.join(syms)]+[b''.join(r) for r in rels]+[note,bytes(namebytes)]
    if linux:contents.insert(noteindex,linux)
    payload=bytearray(b'\0'*EH.size);headers=[b'\0'*SH.size]
    for i in range(1,len(names)):
        payload.extend(b'\0'*(align(len(payload))-len(payload)));offset=len(payload);payload.extend(contents[i])
        typ=3;flags=link=info=entsize=0;boundary=1;size=len(contents[i])
        if i<=n:
            typ,flags=PROPERTIES[secs[i-1]['name']];size=secs[i-1]['size']*8;boundary=8
        elif i==symindex:typ=2;link=strindex;info=locals_count;entsize=SYM.size;boundary=8
        elif symindex<i<noteindex:typ=4;link=symindex;info=i-symindex;entsize=RELA.size;boundary=8
        elif noteindex<=i<shstrindex:typ=7;boundary=4
        headers.append(SH.pack(nameoffsets[i],typ,flags,0,offset,size,link,info,boundary,entsize))
    payload.extend(b'\0'*(align(len(payload))-len(payload)));table=len(payload);payload.extend(b''.join(headers))
    ident=b'\x7fELF\x02\x01\x01'+b'\0'*9
    payload[:EH.size]=EH.pack(ident,1,0,1,0,0,table,FLAGS,EH.size,0,0,SH.size,len(names),shstrindex)
    need(len(payload)<=LIMIT,'sectioned ELF exceeds transport capacity');return bytes(payload)

def decode(data):
    need(EH.size<=len(data)<=LIMIT,'invalid sectioned file size')
    h=EH.unpack_from(data);shoff=h[6];count=h[12];n=(count-5)//2
    need(count in (2*n+5,2*n+6) and 1<=n<=len(PROPERTIES) and h[11]==SH.size,'invalid sectioned table count')
    need(EH.size<=shoff and shoff+count*SH.size==len(data),'invalid sectioned table extent')
    headers=[SH.unpack_from(data,shoff+i*SH.size) for i in range(count)]
    def content(i):
        s=headers[i];need(EH.size<=s[4]<=shoff and s[5]<=shoff-s[4],'section outside file payload')
        return data[s[4]:s[4]+s[5]]
    def cstring(table,offset):
        need(0<=offset<len(table),'string offset outside table');end=table.find(b'\0',offset,min(len(table),offset+65))
        need(end>=0,'unterminated ELF string')
        try:return table[offset:end].decode('ascii')
        except UnicodeDecodeError:raise ValueError('K3 ELF: non-ASCII section/symbol') from None
    names=content(count-1);note=content(count-2)
    prefix=16;fixed=20+len(ABI)+4
    need(len(note)>=prefix+fixed,'short native section note')
    version,trits,octets,alignment=struct.unpack_from('<IIIQ',note,prefix)
    need((version,trits,octets)==(2,27,8) and note[prefix+20:prefix+20+len(ABI)]==ABI,'wrong native section ABI')
    note_count=struct.unpack_from('<I',note,prefix+20+len(ABI))[0]
    need(note_count==n and len(note)>=prefix+fixed+16*n,'invalid native section map')
    secs=[];words=[]
    for i in range(n):
        offset,size=struct.unpack_from('<QQ',note,prefix+fixed+16*i)
        need(offset==len(words) and size<=MAX_WORDS-len(words),'invalid native word extent')
        name=cstring(names,headers[i+1][0]);need(name in PROPERTIES,'unknown native section')
        need(headers[i+1][5]==size*8,'section serialization size mismatch')
        if name=='.bss':need(headers[i+1][1]==8,'.bss must be NOBITS');values=[0]*size
        else:
            raw=content(i+1);need(len(raw)==size*8,'native payload size mismatch')
            values=[w[0] for w in struct.iter_unpack('<q',raw)]
        secs.append({'name':name,'offset':offset,'size':size});words.extend(values)
    strings=content(n+1);symbols=content(n+2);need(len(symbols)%SYM.size==0 and len(symbols)//SYM.size<=65536+n+1,'invalid symbol table')
    records=list(SYM.iter_unpack(symbols));defined=[];symbolnames={};weak=[]
    for i,(name,info,other,section,value,size) in enumerate(records):
        if i<=n:continue
        text=cstring(strings,name);symbolnames[i]=text
        if info==32:weak.append(text)
        need(info in (0,16,32) and other==0 and size==0,'unsupported native symbol metadata')
        if section:
            need(1<=section<=n and value%8==0 and value//8<=secs[section-1]['size'],'invalid native symbol section/value')
            defined.append({'name':text,'offset':secs[section-1]['offset']+value//8,'global':info!=0})
        else:need(info in (16,32) and value==0,'invalid undefined symbol')
    relocs=[];kinds={v:k for k,v in KINDS.items()}
    for i in range(n):
        raw=content(n+3+i);need(len(raw)%RELA.size==0,'invalid section relocation size')
        need(len(relocs)+len(raw)//RELA.size<=131072,'section relocation capacity exceeded')
        for offset,info,addend in RELA.iter_unpack(raw):
            symbol=info>>32;kind=info&0xffffffff
            need(kind in kinds and offset%8==0 and offset//8<secs[i]['size'],'invalid section relocation site/type')
            need(symbol==1 if kind==2 else symbol in symbolnames,'invalid section relocation symbol')
            relocs.append({'offset':secs[i]['offset']+offset//8,'type':kinds[kind],'symbol':'' if kind==2 else symbolnames[symbol],'addend':addend})
    obj={'format':'K3O','version':2,'word_trits':27,'alignment':alignment,'words':words,'symbols':defined,'relocations':relocs,'sections':secs}
    if weak:obj['weak']=weak
    from k3ld import validate_object
    validate_object(obj)
    need(encode(obj)==data,'noncanonical or unsupported native section metadata')
    return obj
