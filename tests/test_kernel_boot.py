#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Verify a no-init boot_defconfig capture made with trace-native-boot.py --milestones."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import sys


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_entry(directory, report, uart, events):
    """Compare a short, unfiltered instruction stream from the same image."""
    early = json.loads((directory/'execution.json').read_bytes())
    require(early['trace'] == 'full instruction stream' and
            early['image_sha256'] == report['image_sha256'], 'different entry trace image')
    with (directory/'selected.k3b').open('rb') as image:
        require(hashlib.file_digest(image, 'sha256').hexdigest() == early['image_sha256'],
                'entry image hash mismatch')
    require(events['fn_k3_iowrite_word'] <= early['instructions'] < events['kernel_trap_entry'],
            'expected an unfiltered trace through UART startup before the first IRQ')
    prefix = (directory/'uart.bin').read_bytes()
    require(prefix and uart.startswith(prefix), 'entry UART differs from the long run')
    expected = {step: report['supervisor_entries'][key]['pc'] for key, step in events.items()
                if step <= early['instructions']}
    count = 0
    with gzip.open(directory/'instructions.gz', 'rb') as stream:
        for line in stream:
            if not line.startswith(b'pc='):
                continue
            count += 1
            if count in expected:
                require(int(line[3:line.index(b' ')]) == expected[count] and
                        b'asid=0 mode=kernel' in line, 'early PC mismatch')
    require(count == early['instructions'], 'truncated entry trace')


def verify(directory, entry_trace=None):
    audit = json.loads((directory/'audit.json').read_bytes())
    layout = json.loads((directory/'selected.map.json').read_bytes())
    report = json.loads((directory/'execution.json').read_bytes())
    require(audit['kbuild_exit'] == 0 and layout == audit['layout'] and
            not any(audit[k] for k in ('missing_objects', 'unresolved', 'duplicate_strong',
                                       'link_error')), 'invalid selected link audit')
    with (directory/'selected.k3b').open('rb') as image:
        require(hashlib.file_digest(image, 'sha256').hexdigest() == report['image_sha256'],
                'wrong guest image')
    require(report['trace'] == 'selected fetches', 'expected --milestones capture')
    require(report['vm_exit'] == 3 and
            report['status'].startswith(f"status=running steps={report['instructions']} "),
            'expected an observation limit in the panic loop')
    uart = (directory/'uart.bin').read_bytes()
    trailer = ''.join(f'r{i} = {value}\n' for i, value in enumerate(report['registers']))
    require(len(report['registers']) == 8 and report['uart_octets'] == len(uart) and
            (directory/'guest.stdout').read_bytes() ==
            uart + (trailer + report['status'] + '\n').encode(), 'inconsistent guest output')

    # Resolve static functions in their defining object. In particular
    # free_initmem must resolve to the K3 override, not the weak fallback.
    names = layout['exports'].copy()
    require(names['start'] == layout['entry'] == layout['base'] == 3**13, 'wrong reset PC')
    for unit, keys in {
        'arch/k3/kernel/head.o': ('start',),
        'arch/k3/kernel/setup.o': ('fn_k3_boot_write', 'fn_free_initmem'),
        'arch/k3/kernel/time.o': ('fn_k3_tick_interrupt',),
        'arch/k3/kernel/clone.o': ('fn_k3_ret_from_fork',),
        'kernel/printk/printk.o': ('fn__printk', 'fn_register_console'),
        'init/main.o': ('fn_start_kernel', 'fn_rest_init', 'fn_kernel_init',
                        'fn_kernel_init_freeable', 'fn_do_initcalls', 'fn_run_init_process'),
        'fs/exec.o': ('fn_kernel_execve',),
        'kernel/panic.o': ('fn_panic',),
    }.items():
        symbols = layout['modules'][audit['objects'].index(unit)]['symbols']
        for key in keys:
            require(names.setdefault(key, symbols[key]) == symbols[key], 'wrong binding for '+key)

    ticks = ('kernel_trap_entry', 'fn_do_IRQ', 'fn_k3_tick_interrupt',
             'fn_tick_handle_periodic', 'fn_do_timer', 'fn_update_process_times')
    chain = ('start', 'fn_k3_boot_start', 'fn_start_kernel', 'fn__printk',
             'fn_register_console', 'fn_k3_boot_write', 'fn_writeb', 'fn_k3_iowrite_word',
             'fn_sched_init', 'fn_workqueue_init_early', 'fn_init_IRQ', 'fn_time_init',
             *ticks, 'fn_rest_init', 'fn_schedule', 'fn_k3_swap_context',
             'fn_k3_ret_from_fork', 'fn_schedule_tail', 'fn_kernel_init',
             'fn_kernel_init_freeable', 'fn_do_initcalls', 'fn_console_on_rootfs',
             'fn_init_eaccess', 'fn_mount_root', 'fn_free_initmem', 'fn_free_reserved_area',
             'fn_run_init_process', 'fn_kernel_execve', 'fn_panic')
    watch = {names[key]: key for key in chain}
    require(len(watch) == len(chain), 'unexpected entry point alias')
    first, calls = {}, []
    last = 0
    saved_pc = None
    with gzip.open(directory/'instructions.gz', 'rt') as stream:
        for line in stream:
            fields = dict(item.split('=', 1) for item in line.split())
            pc, step = int(fields['pc']), int(fields['fetched'])
            require(last < step <= report['instructions'], 'non-monotone fetch trace')
            last = step
            require(fields['after_asid'] == '0' and fields['after_mode'] == 'kernel',
                    'unexpected guest context')
            key = watch.get(pc)
            if key is None:
                continue
            if key not in first:
                first[key] = step
                require(report['supervisor_entries'][key] == dict(pc=pc, instruction=step),
                        'summary differs from raw trace for '+key)
                if key in ticks:
                    require(fields.get('reason') == 'interrupt' and fields.get('code') == '0',
                            'missing native timer IRQ at '+key)
                    if key == 'kernel_trap_entry':
                        saved_pc = fields['saved_pc']
                    require(saved_pc == fields['saved_pc'], 'timer context changed at '+key)
            if key in ('fn_run_init_process', 'fn_kernel_execve', 'fn_panic'):
                calls.append(key)
    require(tuple(first) == chain and first['start'] == 1, 'incomplete or reordered boot path')
    require(calls == ['fn_run_init_process', 'fn_kernel_execve'] * 4 + ['fn_panic'],
            'unexpected exec or panic call sequence')

    attempts = re.findall(rb'^Run (\S+) as init process$', uart, re.MULTILINE)
    require(attempts == [b'/sbin/init', b'/etc/init', b'/bin/init', b'/bin/sh'],
            'unexpected UART init attempts')
    require(uart.startswith(b'Linux version 6.18.67 ') and
            b'Freeing unused kernel image (initmem) memory:' in uart and
            uart.find(b'Kernel panic - not syncing: No working init found') >
            uart.index(b'Run /bin/sh as init process'), 'missing Linux no-init panic')
    if entry_trace:
        check_entry(entry_trace, report, uart, first)
    print(f"{len(audit['objects'])} objects, {layout['word_count']} cells, "
          f"start_kernel at fetch {first['fn_start_kernel']}, "
          f"panic at fetch {first['fn_panic']}, {len(uart)} UART octets")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--entry-trace', type=Path, help='short full trace of the same image')
    args = parser.parse_args()
    try:
        verify(args.capture, args.entry_trace)
    except (OSError, EOFError, KeyError, IndexError, ValueError, TypeError) as exc:
        sys.exit(f'kernel boot evidence: {exc}')
