#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Link the audited upstream object set and record a bounded K3 supervisor trace.

The selected image is distinct from Kbuild's complete vmlinux target. A guest
trap, an instruction limit or a halt is recorded as such, never as a boot.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
MILESTONES = ('start', 'fn_k3_boot_start', 'fn_k3_boot_bind_task', 'fn_start_kernel',
              'fn_boot_cpu_init', 'fn__printk', 'fn_setup_arch', 'fn_register_console',
              'fn_k3_boot_write', 'fn_writeb', 'fn_k3_iowrite_word', 'fn_k3_boot_memory',
              'fn_memblock_add', 'fn___memblock_reserve', 'fn_setup_initial_init_mm',
              'fn_free_area_init', 'fn_memblock_alloc_try_nid', 'fn_setup_command_line',
              'fn_setup_per_cpu_areas', 'fn_mm_core_init', 'fn_memblock_free_all',
              'fn_sched_init', 'fn_early_irq_init',
              'fn_init_IRQ', 'fn_rest_init', 'fn_kernel_init', 'fn_panic', 'kernel_trap_entry')
REGISTERS = b''.join(b'r%d = (-?[0-9]+)\n' % i for i in range(8))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def link_image(work, dest):
    audit = json.loads((work/'boot-link.json').read_text())
    require(audit['kbuild_exit'] == 0 and not any(audit[field] for field in
            ('missing_objects', 'unresolved', 'duplicate_strong', 'link_error')) and audit['layout'],
            'run a successful audit-native-link.py --build --large-image first')
    units = audit['objects']
    require(units[0] == 'arch/k3/kernel/head.o' and
            audit['exports']['fn_start_kernel'] == ['init/main.o'] and
            audit['exports']['fn_k3_boot_start'] == ['arch/k3/kernel/sched.o'],
            'unexpected entry providers')
    paths = [work/'out'/unit for unit in units]
    require(all(p.resolve().is_relative_to(work/'out') and p.suffix == '.o' for p in paths),
            'input outside the Kbuild object tree')
    image = dest/'selected.k3b'
    symbols = dest/'selected.map.json'
    subprocess.run([sys.executable, ROOT/'tools/k3ld.py', '--entry', 'start', '--base', str(3**13),
                    '--large-image', '--map', symbols, *paths, '-o', image], check=True)
    layout = json.loads(symbols.read_text())
    require(layout == audit['layout'], 'link layout changed since the Kbuild audit')
    names = layout['exports']
    require(layout['base'] == layout['entry'] == names['start'] == names['g__stext'],
            'kernel reset address mismatch')
    require(names['g_init_stack'] == names['g_init_thread_info'] == names['g___start_init_stack']
            and names['g___end_init_stack'] - names['g_init_stack'] == 3**8,
            'invalid initial supervisor stack')
    bounds = [names[key] for key in ('g__stext', 'g__etext', 'g___start_rodata', 'g___end_rodata',
              'g__sdata', 'g__edata', 'g___init_begin', 'g__sinittext', 'g__einittext',
              'g___init_end', 'g___bss_start', 'g___bss_stop')]
    require(bounds == sorted(bounds) and bounds[-1] <= layout['base'] + layout['word_count']
            and names['g__sinittext'] <= names['fn_start_kernel'] < names['g__einittext'],
            'invalid kernel section layout')
    # Resolve local callbacks only in their defining translation units.
    for unit, keys in [('arch/k3/kernel/setup.o', ('fn_k3_boot_write', 'fn_k3_boot_memory')),
                       ('init/main.o', ('fn_setup_command_line',))]:
        local = layout['modules'][units.index(unit)]['symbols']
        names.update({key: local[key] for key in keys if key in local})
    return image, names


def observe(image, names, dest, steps):
    command = [ROOT/'build/k3vm', '--control', '--memory-limit', str(128*1024*1024),
               '-t', '-d', '-s', str(steps), image]
    watch = {names[key]: key for key in MILESTONES if key in names}
    hits = {}
    count = 0
    with (dest/'guest.stdout').open('wb') as output, gzip.open(dest/'instructions.gz', 'wb', compresslevel=1) as log:
        with subprocess.Popen(command, stdout=output, stderr=subprocess.PIPE) as vm:
            for line in vm.stderr:
                log.write(line)
                if not line.startswith(b'pc=') or b'<fetch fault>' in line:
                    continue
                count += 1
                pc = int(line[3:line.index(b' ')])
                if pc in watch and pc not in hits and b'asid=0 mode=kernel' in line:
                    hits[pc] = count
            code = vm.wait()
    stdout = (dest/'guest.stdout').read_bytes()
    trailer = re.search(REGISTERS + rb'(status=[^\n]+)\n\Z', stdout)
    require(trailer, 'no VM stop report, inspect instructions.gz and guest.stdout')
    uart = stdout[:trailer.start()]
    (dest/'uart.bin').write_bytes(uart)
    events = {watch[pc]: {'instruction': index, 'pc': pc} for pc, index in hits.items()}
    with image.open('rb') as payload:
        digest = hashlib.file_digest(payload, 'sha256').hexdigest()
    report = dict(scope='selected upstream Kbuild objects', vm_exit=code, instructions=count,
                  image_sha256=digest,
                  status=trailer[9].decode(), registers=list(map(int, trailer.groups()[:8])),
                  supervisor_entries=events, uart_octets=len(uart))
    (dest/'execution.json').write_text(json.dumps(report, indent=2)+'\n')
    print(report['status'], 'UART octets', len(uart))
    for name, event in events.items():
        print(name, event['pc'], 'instruction', event['instruction'])
    require(hits.get(names['start']) == 1, 'first instruction is not the linked entry')
    if 'fn_start_kernel' in events:
        chain = MILESTONES[:4]
        require(all(key in events for key in chain) and
                all(events[a]['instruction'] < events[b]['instruction']
                    for a, b in zip(chain, chain[1:])), 'invalid supervisor startup sequence')
    return code


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='new evidence directory')
    parser.add_argument('--steps', type=int, default=1000000)
    args = parser.parse_args()
    require(args.steps > 0, 'expected a positive observation limit')
    dest = args.output.resolve()
    dest.mkdir(parents=True)
    image, names = link_image(args.workdir.resolve(), dest)
    return observe(image, names, dest, args.steps)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (KeyError, ValueError, OSError, subprocess.CalledProcessError) as exc:
        sys.exit(f'trace-native-boot: {exc}')
