#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Kbuild archive selection and the T27 built-in kernel ELF boundary.

The modpost object is an ELF64 ET_REL view of the ordered contributions.
Offsets, symbol values and RELA addends in this view are *octets*. Final
linking reads the original inputs, as required by scripts/link-vmlinux.sh.
This format is not a Linux module ABI.
"""
import argparse
from array import array
from collections import defaultdict
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from k3elf import ABI, EH, SH, SYM, RELA, KINDS, align, need
from k3elf_sections import PROPERTIES, section_for, linux_notes
from k3ld import read_object

REL_FLAGS = 0x4b330003
IDENT = b'\x7fELF\x02\x01\x01' + bytes(9)


def members(path):
    """Kbuild creates thin archives. ar supplies only the ordered file names."""
    with path.open('rb') as stream:
        magic = stream.read(8)
    if magic != b'!<thin>\n':
        need(magic != b'!<arch>\n', 'only thin kernel archives are supported')
        return None
    names = subprocess.check_output(['ar', 't', str(path)], text=True).splitlines()
    result = []
    for name in names:
        item = Path(name)
        need(item.resolve().is_relative_to(path.parent.resolve()),
             'thin archive member outside output directory: ' + name)
        result.append(item)
    return result


def select(whole, group, output):
    """Resolve archive groups to a fixed point, without pulling for weak imports."""
    chosen = []
    provided, wanted = set(), set()
    paths = set()
    def load(path):
        need(output.resolve() != path.resolve(), 'output would replace an input')
        obj = read_object(path)
        need(obj['version'] == 2, 'kernel input needs native sections: ' + str(path))
        return obj

    def include(path, obj):
        need(len(chosen) < 1024, 'too many kernel objects')
        chosen.append((path, obj))
        paths.add(path.resolve())
        provided.update(s['name'] for s in obj['symbols'] if s['global'])
        local = {s['name'] for s in obj['symbols']} | set(obj.get('weak', ()))
        wanted.update(r['symbol'] for r in obj['relocations']
                      if r['symbol'] and r['symbol'] not in local)
        wanted.difference_update(provided)

    for path in whole + group:
        need(path.resolve() != output.resolve(), 'output would replace an input')
    for path in whole:
        archive = members(path)
        for item in [path] if archive is None else archive:
            include(item, load(item))
    pending = {}
    for path in group:
        archive = members(path)
        if archive is None:
            include(path, load(path))
            continue
        for item in archive:
            if item.resolve() not in paths:
                pending[item] = load(item)
    while pending:
        count = len(pending)
        for item, obj in list(pending.items()):
            if item.resolve() in paths:
                pending.pop(item)
            elif any(s['global'] and s['name'] in wanted for s in obj['symbols']):
                include(item, pending.pop(item))
        if len(pending) == count:
            break
    need(chosen, 'empty kernel link')
    return chosen


def cells(words):
    data = array('q', words)
    if sys.byteorder != 'little':
        data.byteswap()
    return data.tobytes()


def note(kind):
    desc = struct.pack('<III', kind, 27, 8) + ABI
    return struct.pack('<III', 3, len(desc), kind) + b'K3\0\0' + desc


def publish(path, data):
    with tempfile.TemporaryDirectory(dir=path.parent, prefix='.k3ld-') as scratch:
        temp = Path(scratch) / 'image'
        temp.write_bytes(data)
        temp.replace(path)


class Strings:
    def __init__(self):
        self.data = bytearray(b'\0')
        self.offsets = {'': 0}

    def add(self, name):
        if name not in self.offsets:
            self.offsets[name] = len(self.data)
            self.data.extend(name.encode('ascii') + b'\0')
        return self.offsets[name]


class Elf:
    def __init__(self):
        self.names = Strings()
        self.payload = bytearray(EH.size)
        self.headers = [bytes(SH.size)]

    def add(self, name, data, kind, flags=0, boundary=1, link=0, info=0, stride=0,
            address=0, size=None):
        self.payload.extend(bytes(align(len(self.payload), boundary) - len(self.payload)))
        self.headers.append(SH.pack(self.names.add(name), kind, flags, address,
                                    len(self.payload), len(data) if size is None else size,
                                    link, info, boundary, stride))
        self.payload.extend(data)
        return len(self.headers) - 1

    def finish(self, flags):
        self.names.add('.shstrtab')
        idx = self.add('.shstrtab', self.names.data, 3)
        self.payload.extend(bytes(align(len(self.payload)) - len(self.payload)))
        off = len(self.payload)
        self.payload.extend(b''.join(self.headers))
        self.payload[:EH.size] = EH.pack(IDENT, 1, 0, 1, 0, 0, off, flags,
                                        EH.size, 0, 0, SH.size, len(self.headers), idx)
        return self.payload


def partial(inputs):
    sections = {}
    offsets = []
    winners = {}
    undefined = {}
    notes = bytearray()
    for i, (path, obj) in enumerate(inputs):
        bases = []
        for sec in obj['sections']:
            name, start, count = sec['name'], sec['offset'], sec['size']
            data = sections.setdefault(name, bytearray())
            # Preserve the original congruence of every aligned symbol.
            if name != '.modinfo':
                pad = (start - len(data) // 8) % obj['alignment']
                data.extend(bytes(pad * 8))
            bases.append((name, len(data)))
            words = obj['words'][start:start + count]
            data.extend(bytes(words) if name == '.modinfo' else cells(words))
        offsets.append(bases)
        notes.extend(linux_notes(obj))
        weak = set(obj.get('weak', ()))
        local = set()
        for sym in obj['symbols']:
            name = sym['name']
            local.add(name)
            if not sym['global']:
                continue
            if name not in winners or winners[name][1] and name not in weak:
                winners[name] = (i, name in weak)
            elif name not in weak:
                raise ValueError('duplicate export: ' + name + ' in ' + str(path))
        for rel in obj['relocations']:
            name = rel['symbol']
            if name and name not in local:
                undefined[name] = undefined.get(name, True) and name in weak

    def where(i, offset):
        obj = inputs[i][1]
        j = section_for(obj, offset)
        name, base = offsets[i][j]
        return name, base + (offset - obj['sections'][j]['offset']) * (1 if name == '.modinfo' else 8)

    elf = Elf()
    indices = {}
    strings = Strings()
    symbols = bytearray(SYM.size)
    for name, data in sections.items():
        typ, flags = PROPERTIES[name]
        indices[name] = elf.add(name, b'' if typ == 8 else data, typ, flags,
                                1 if name == '.modinfo' else 8, size=len(data))
        symbols.extend(SYM.pack(0, 3, 0, indices[name], 0, 0))
    lookup = {}
    for glob in (False, True):
        if glob:
            first_global = len(symbols) // SYM.size
        for i, (_, obj) in enumerate(inputs):
            for sym in obj['symbols']:
                name = sym['name']
                if sym['global'] != glob or glob and winners[name][0] != i:
                    continue
                section, value = where(i, sym['offset'])
                binding = (2 if winners[name][1] else 1) if glob else 0
                lookup[None if glob else i, name] = len(symbols) // SYM.size
                symbols.extend(SYM.pack(strings.add(name), binding * 16, 0,
                                        indices[section], value, 0))
    for name, weak in sorted(undefined.items()):
        if name not in winners:
            lookup[None, name] = len(symbols) // SYM.size
            symbols.extend(SYM.pack(strings.add(name), 32 if weak else 16, 0, 0, 0, 0))
    relas = defaultdict(bytearray)
    for i, (_, obj) in enumerate(inputs):
        for rel in obj['relocations']:
            section, site = where(i, rel['offset'])
            need(section != '.modinfo', 'relocation inside module metadata')
            name = rel['symbol']
            if rel['type'] == 'BASE27':
                target, addend = where(i, rel['addend'])
                index = indices[target]
            else:
                index = lookup[i, name] if (i, name) in lookup else lookup[None, name]
                addend = rel['addend'] * 8
            relas[section].extend(RELA.pack(site, (index << 32) | KINDS[rel['type']], addend))
    stridx = elf.add('.strtab', strings.data, 3)
    symidx = elf.add('.symtab', symbols, 2, boundary=8, link=stridx,
                     info=first_global, stride=SYM.size)
    for name, data in relas.items():
        elf.add('.rela' + name, data, 4, boundary=8, link=symidx,
                info=indices[name], stride=RELA.size)
    if notes:
        elf.add('.note.Linux', notes, 7, boundary=4)
    elf.add('.note.k3.abi', note(3), 7, boundary=4)
    elf.add('.note.GNU-stack', b'', 1)
    return elf.finish(REL_FLAGS)


PH = struct.Struct('<IIQQQQQQ')
EXEC_FLAGS = 0x4b330004
# Section name, first and one-past native linker symbols, ELF permissions.
REGIONS = (
    ('.text', 'g__stext', 'g___start_rodata', 5),
    ('.rodata', 'g___start_rodata', 'g__sdata', 4),
    ('.data', 'g__sdata', 'g___init_begin', 6),
    ('.init.text', 'g__sinittext', 'g__einittext', 5),
    ('.init.data', 'g__einittext', 'g___init_end', 6),
    ('.bss', 'g___bss_start', 'g___bss_stop', 6),
)


def regions(exports):
    for name, first, last, flags in REGIONS:
        need(first in exports and last in exports, 'missing linker bounds for ' + name)
        yield name, exports[first], exports[last], flags


def section_flags(flags):
    return 2 | (1 if flags & 2 else 0) | (4 if flags & 1 else 0)


def read_layout(script):
    """Accept the native script dialect only, including generated geometry."""
    import re
    from k3ld import THREAD_WORDS, PAGE_CELLS
    match = re.fullmatch(
        r'OUTPUT_ARCH\(k3\)ENTRY\(start\)K3_T27_LAYOUT_V1\(([0-9]+),([0-9]+),([0-9]+)\)',
        ''.join(script.read_text().split()))
    need(match, 'expected OUTPUT_ARCH(k3), ENTRY(start) and K3_T27_LAYOUT_V1')
    base, page, stack = map(int, match.groups())
    need((page, stack) == (PAGE_CELLS, THREAD_WORDS) and base % page == 0,
         'incompatible kernel page/stack geometry')
    return base


def executable(inputs, base):
    """Serialize linked PT_LOADs in ELF octets. The VM consumes native cells."""
    from k3ld import link, THREAD_WORDS
    import hashlib
    objs = [obj for _, obj in inputs]
    need(objs[0]['sections'][0]['name'] == '.head.text', 'missing first .head.text')
    words, entry, layout = link(objs, base, 'start', large_image=True)
    exp = layout['exports']
    need(entry == base, 'start must be the first native cell')
    need(exp['g_init_thread_info'] == exp['g_init_stack'] and
         exp['g___end_init_stack'] == exp['g_init_stack'] + THREAD_WORDS and
         exp['g_init_stack'] % THREAD_WORDS == 0, 'misplaced kernel stack')
    # Pad to the same protection boundaries as k3_protect_image().
    spans = list(regions(exp))
    elf = Elf()
    count = len(spans) + 1
    elf.payload.extend(bytes(count * PH.size))
    cursor = base
    for i, (name, start, stop, flags) in enumerate(spans):
        need(cursor == start and start <= stop, 'noncontiguous kernel regions')
        cursor = stop
        values = words[start - base:stop - base]
        bss = name == '.bss'
        need(not bss or not any(values), 'initialized kernel BSS')
        data = b'' if bss else cells(values)
        length = (stop - start) * 8
        elf.add(name, data, 8 if bss else 1, section_flags(flags), 8, address=start * 8, size=length)
        PH.pack_into(elf.payload, EH.size + i * PH.size, 1, flags, len(elf.payload) - len(data),
                     start * 8, start * 8, len(data), length, 8)
    need(cursor == base + len(words), 'kernel extent mismatch')
    PH.pack_into(elf.payload, EH.size + len(spans) * PH.size,
                 0x6474e551, 6, 0, 0, 0, 0, 0, 8)
    # Native modinfo cells are resident read-only records. Expose a separate
    # octet stream for the standard modules.builtin.modinfo extraction rule.
    info = bytearray()
    for obj in objs:
        for sec in obj['sections']:
            if sec['name'] == '.modinfo':
                info.extend(bytes(obj['words'][sec['offset']:sec['offset'] + sec['size']]))
    elf.add('.modinfo', info, 1)
    elf.add('.note.k3.abi', note(4), 7, boundary=4)
    linux = b''.join(linux_notes(o) for o in objs)
    if linux:
        elf.add('.note.Linux', linux, 7, boundary=4)
    elf.add('.note.gnu.build-id', struct.pack('<III', 4, 20, 3) + b'GNU\0' + bytes(20),
            7, boundary=4)
    digest_site = len(elf.payload) - 20

    symbols = bytearray(SYM.size)
    strings = Strings()
    def symbol(name, value, binding):
        for i, (_, start, stop, _) in enumerate(spans):
            if start <= value < stop or value == stop == cursor:
                symbols.extend(SYM.pack(strings.add(name), binding, 0, i+1, value * 8, 0))
                return
        raise ValueError('symbol outside kernel: ' + name)

    weak = set()
    strong = set()
    for obj, module in zip(objs, layout['modules']):
        for sym in obj['symbols']:
            name = sym['name']
            if not sym['global']:
                symbol(name, module['symbols'][name], 0)
            elif name in obj.get('weak', ()):
                weak.add(name)
            else:
                strong.add(name)
    locals_count = len(symbols) // SYM.size
    for name, value in exp.items():
        symbol(name, value, 32 if name in weak and name not in strong else 16)
    strings_idx = elf.add('.strtab', strings.data, 3)
    elf.add('.symtab', symbols, 2, boundary=8, link=strings_idx,
            info=locals_count, stride=SYM.size)
    data = elf.finish(EXEC_FLAGS)
    fields = list(EH.unpack_from(data))
    fields[1], fields[4], fields[5] = 2, entry * 8, EH.size
    fields[9], fields[10] = PH.size, count
    EH.pack_into(data, 0, *fields)
    data[digest_site:digest_site+20] = hashlib.sha1(data).digest()
    return data


def read_exec(path):
    data = path.read_bytes()
    h = EH.unpack_from(data)
    need(h[0] == IDENT and h[1:4] == (2, 0, 1) and h[7] == EXEC_FLAGS and
         h[8:12] == (EH.size, PH.size, len(REGIONS)+1, SH.size) and h[4] % 8 == 0 and
         h[5] == EH.size and h[5]+h[10]*PH.size <= h[6] and
         h[6] + h[12] * SH.size <= len(data) and 0 < h[13] < h[12],
         'invalid T27 kernel ELF')
    headers = [SH.unpack_from(data, h[6]+i*SH.size) for i in range(h[12])]
    for s in headers:
        need(s[1] == 8 or s[4]+s[5] <= len(data), 'truncated kernel section')
    names = headers[h[13]]
    need(names[1] == 3, 'invalid section string table')
    table = data[names[4]:names[4]+names[5]]
    notes = [s for s in headers if table.startswith(b'.note.k3.abi\0', s[0])]
    need(len(notes) == 1 and notes[0][1] == 7 and
         data[notes[0][4]:notes[0][4]+notes[0][5]] == note(4), 'invalid K3 kernel ABI note')
    return data, h, headers


def symbol_rows(data, headers):
    sym, = [s for s in headers if s[1] == 2]
    need(sym[9] == SYM.size and sym[6] < len(headers) and headers[sym[6]][1] == 3,
         'invalid kernel symbol table')
    strings = headers[sym[6]]
    table = data[strings[4]:strings[4]+strings[5]]
    rows = []
    for name, binding, _, idx, value, _ in SYM.iter_unpack(data[sym[4]:sym[4]+sym[5]]):
        if not name:
            continue
        need(value % 8 == 0 and 0 < idx < len(headers), 'invalid kernel symbol')
        section = headers[idx]
        need(section[2] & 2 and section[3] <= value <= section[3]+section[5],
             'kernel symbol outside its section')
        kind = ('W' if binding >> 4 == 2 else 'B' if section[1] == 8 else
                'T' if section[2] & 4 else 'D' if section[2] & 1 else 'R')
        text = table[name:table.index(0, name)].decode('ascii')
        rows.append((value // 8, kind if binding >> 4 else kind.lower(), text))
    return sorted(rows)


def nm(path):
    data, _, headers = read_exec(path)
    for value, kind, name in symbol_rows(data, headers):
        print(f'{value:016x} {kind} {name}')


def boot_image(path, output, map_path=None):
    from k3ld import write_payload, LARGE_WORDS, MAX, ROOT, PAGE_CELLS
    data, h, headers = read_exec(path)
    paths = [path, output] + ([map_path] if map_path else [])
    need(len({p.resolve() for p in paths}) == len(paths), 'kernel and outputs must be distinct')
    base = h[4] // 8
    exports = {}
    for value, kind, name in symbol_rows(data, headers):
        if kind.isupper():
            need(name not in exports, 'duplicate export: ' + name)
            exports[name] = value
    need(base % PAGE_CELLS == 0 and exports.get('start') == base,
         'kernel entry does not match start')
    words = []
    spans = list(regions(exports))
    allocated = [s for s in headers if s[2] & 2]
    need(len(allocated) == len(spans), 'unexpected allocated sections')
    strings = headers[h[13]]
    labels = data[strings[4]:strings[4]+strings[5]]
    for i in range(h[10]):
        typ, flags, off, va, pa, length, size, boundary = PH.unpack_from(data, h[5] + i*PH.size)
        if i == len(spans):
            need(typ == 0x6474e551 and flags == 6 and length == size == 0,
                 'missing or executable kernel stack')
            continue
        name, first, last, permissions = spans[i]
        section = allocated[i]
        bss = name == '.bss'
        need(typ == 1 and flags == permissions and va == pa == (base+len(words))*8
             and off % 8 == 0 and off + length <= len(data)
             and length == (0 if bss else size) and size % 8 == 0 and boundary == 8
             and len(words) + size // 8 <= LARGE_WORDS, 'invalid kernel load segment')
        # objcopy may move the empty file span of SHT_NOBITS independently.
        need(labels.startswith(name.encode('ascii')+b'\0', section[0])
             and section[1] == (8 if bss else 1) and section[2] == section_flags(flags)
             and section[3] == va == first*8 and section[5] == size == (last-first)*8
             and (bss or section[4] == off), 'inconsistent load section ' + name)
        if name == '.init.text':
            need(va <= exports.get('fn_start_kernel', -1)*8 < va+size,
                 'start_kernel outside init text')
        words.extend(v for v, in struct.iter_unpack('<q', data[off:off+length]))
        words.extend([0]*((size-length)//8))
    need(words and all(-MAX <= v <= MAX for v in words), 'invalid native kernel payload')
    with tempfile.TemporaryDirectory(dir=output.parent, prefix='.k3boot-') as d:
        src, temp = Path(d)/'linked.s', Path(d)/'linux.k3b'
        write_payload(src, words)
        subprocess.run([os.environ.get('K3ASM', str(ROOT/'build/k3asm')), '--large-image',
                        '--base', str(base), '--entry', str(base), '-b', str(src),
                        '-o', str(temp)], check=True)
        if map_path:
            info = dict(format='K3-link-map', version=1, entry=base, base=base,
                        word_count=len(words), exports=exports)
            publish(map_path, (json.dumps(info, sort_keys=True, indent=2)+'\n').encode())
        temp.replace(output)
    print(f'{output}: {len(words)} cells, start={base}')


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('-r', action='store_true')
    parser.add_argument('--script', type=Path)
    parser.add_argument('--build-id', choices=['sha1'])
    parser.add_argument('-z', choices=['noexecstack'], required=True)
    parser.add_argument('-o', type=Path, required=True)
    parser.add_argument('--whole-archive', type=Path, nargs='+', required=True)
    parser.add_argument('--no-whole-archive', action='store_true', required=True)
    parser.add_argument('--start-group', type=Path, nargs='*', required=True)
    parser.add_argument('--end-group', action='store_true', required=True)
    args = parser.parse_args()
    try:
        inputs = select(args.whole_archive, args.start_group, args.o)
        if args.r:
            need(not args.script and not args.build_id, 'unexpected final link option')
            data = partial(inputs)
        else:
            need(args.script and args.build_id, 'kernel needs --script and --build-id=sha1')
            data = executable(inputs, read_layout(args.script))
        publish(args.o, data)
    except (ValueError, OSError, subprocess.CalledProcessError, struct.error) as exc:
        print('k3ld: ' + str(exc), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Pack a Kbuild T27 vmlinux for K3VM',
                                     allow_abbrev=False)
    parser.add_argument('kernel', type=Path)
    parser.add_argument('-o', type=Path, required=True)
    parser.add_argument('--map', type=Path, help='write the native symbol map in cells')
    args = parser.parse_args()
    try:
        boot_image(args.kernel, args.o, args.map)
    except (ValueError, OSError, subprocess.CalledProcessError, struct.error) as exc:
        parser.error(str(exc))
