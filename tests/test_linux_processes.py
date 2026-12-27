#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Trace native fork, exec, exit and wait from a live Linux PID 1 console."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import pty
import re
import secrets
import select
import subprocess
import sys
import termios
import time
from test_trinitas_boot import ROOT, PROMPT, check_vmlinux, require, watch_points

CALLS = ('fn_sys_fork', 'fn_kernel_clone', 'fn_copy_thread', 'fn_k3_copy_image',
         'fn_sys_execve', 'fn_k3_start_thread', 'fn_sys_exit', 'fn_do_exit',
         'fn_sys_wait4', 'fn_kernel_wait4', 'fn_k3_mm_drop', 'fn_release_task',
         'fn_sys_pipe2', 'fn_do_close_on_exec', 'fn_sys_getuid', 'fn_sys_getgid',
         'fn_sys_geteuid', 'fn_sys_getegid',
         'fn_sys_getppid', 'fn_sys_getpid', 'fn_start_kernel', 'start')


def interact(vm, master, log):
    deadline = time.monotonic() + 600
    uart = bytearray()

    def receive():
        left = deadline - time.monotonic()
        if left <= 0 or not select.select([vm.stdout], [], [], left)[0]:
            raise TimeoutError('no response from guest')
        chunk = os.read(vm.stdout.fileno(), 8192)
        require(chunk, 'VM stopped before returning to ksh')
        log.write(chunk)
        log.flush()
        uart.extend(chunk)
        for error in (b'Kernel panic', b'WARNING: CPU:', b'BUG:', b'K3 user fault'):
            require(error not in uart, 'guest reported ' + error.decode())

    def run(cmd):
        offset = len(uart)
        data = cmd + b'\r'
        require(os.write(master, data) == len(data), 'short command write')
        receive()
        while not uart.endswith(PROMPT):
            receive()
        echo, _, result = uart[offset:-len(PROMPT)].partition(b'\n')
        require(echo == cmd, 'bad command echo')
        return bytes(result)

    while not uart.endswith(PROMPT):
        receive()
    require(uart.startswith(b'Linux version 6.18.67 ') and
            b'Trinitas kinit (PID 1)\n' in uart, 'wrong kernel or init')
    require(run(b'pid') == b'1\n', 'wrong parent')
    token = secrets.token_hex(8).encode()
    require(not run(b'export PROBE=' + token), 'environment setup failed')
    result = run(b'run pid')
    match = re.fullmatch(rb'pid=(\d+) ppid=1\n', result)
    require(match and int(match[1]) > 1, 'wrong child identity: ' + repr(result))
    require(run(b'echo $?') == b'0\n', 'child status')
    require(run(b'run id') == b'uid=0 gid=0 euid=0 egid=0\n', 'child credentials')
    require(run(b'run /bin/kbox echo ' + token) == token + b'\n', 'exec argv mismatch')
    require(b'PROBE=' + token in run(b'run env').splitlines(), 'exec envp mismatch')
    require(not run(b'run false') and run(b'echo $?') == b'1\n', 'nonzero child status')
    require(run(b'run /missing-' + token) == b'run: execve -2\n' and
            run(b'echo $?') == b'127\n', 'exec failure or wait status lost')
    require(run(b'pid') == b'1\n', 'parent did not resume')
    os.write(master, b'\x1d')
    vm.wait(timeout=10)
    trailer = vm.stdout.read()
    log.write(trailer)
    stopped = re.fullmatch(rb'status=running steps=(\d+) pc=(\d+)\n', trailer)
    require(vm.returncode == 130 and stopped, 'expected a live Linux console')
    return dict(pid=int(match[1]), token=token.decode(), instructions=int(stopped[1]))


def verify(path, names, entry, returned):
    by_pc = {address: name for name, address in names.items()}
    events = []
    users = []
    pipe = None
    current = None
    previous = 0
    with path.open() as stream:
        for line in stream:
            fields = dict(piece.split('=', 1) for piece in line.split())
            step = int(fields['fetched'])
            require(step > previous, 'out of order trace')
            previous = step
            pc = int(fields['pc'])
            asid = int(fields['after_asid'])
            if pc in (entry, returned):
                require(asid and fields['after_mode'] == 'user', 'bad user return')
                if pc == entry:
                    users.append(asid)
                    if current is not None:
                        current['exec_asid'] = asid
                elif current is not None and asid != users[0] and 'exec_asid' not in current:
                    current['fork_asid'] = asid
                # The child may exit before its parent even returns from
                # fork. Only the return after release_task ends the wait.
                elif current is not None and asid == users[0] and 'fn_release_task' in current:
                    current['parent_return'] = step
                    current = None
                continue
            require(asid == 0 and fields['after_mode'] == 'kernel', 'bad kernel entry')
            name = by_pc[pc]
            if name == 'fn_sys_pipe2':
                require(pipe is None and current is None, 'unexpected pipe creation')
                pipe = step
            if name == 'fn_sys_fork':
                require(current is None and pipe, 'unreaped child or missing exec pipe')
                current = {'fn_sys_pipe2': pipe}
                pipe = None
                events.append(current)
            if current is not None:
                current.setdefault(name, step)
    require(len(users) == 6 and len(events) == 6 and current is None, 'incomplete process trace')
    for i, event in enumerate(events):
        chain = ['fn_sys_fork', 'fn_kernel_clone', 'fn_copy_thread', 'fn_k3_copy_image',
                 'fn_sys_execve', 'fn_sys_exit', 'fn_do_exit', 'parent_return']
        require(all(event[x] < event[y] for x, y in zip(chain, chain[1:])), 'bad child lifecycle')
        require(event['fn_sys_wait4'] < event['fn_kernel_wait4'] <
                event['fn_release_task'] < event['parent_return'] and
                event['fn_do_exit'] < event['fn_release_task'], 'wait did not reap the child')
        require(event['fork_asid'] != users[0], 'fork shares parent ASID')
        require(event['fn_anon_pipe_read'] < event['fn_sys_wait4'], 'no parent pipe read')
        if i < 5:
            require(event['exec_asid'] not in (event['fork_asid'], users[0]) and
                    event['fn_sys_execve'] < event['fn_do_close_on_exec'] <
                    event['fn_k3_start_thread'] < event['fn_sys_exit'],
                    'exec failed to replace address space')
            if i == 1:
                for call in ('getuid', 'getgid', 'geteuid', 'getegid'):
                    require(event['fn_k3_start_thread'] < event['fn_sys_' + call] <
                            event['fn_sys_exit'], 'missing child credential call')
        else:
            require('exec_asid' not in event and 'fn_k3_start_thread' not in event,
                    'failed exec changed address space')
            require(event['fn_sys_execve'] < event['fn_anon_pipe_write'] < event['fn_sys_exit'],
                    'no child exec error on pipe')
    return events


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True, help='Kbuild output directory')
    parser.add_argument('--output', type=Path, required=True, help='new validation directory')
    args = parser.parse_args()
    out = args.out
    args.image = out/'vmlinux.k3b'
    args.vmlinux = out/'vmlinux'
    args.map = out/'vmlinux.map.json'
    args.output.mkdir(parents=True)
    kernel, init, box = [json.loads((out/(n+'.map.json')).read_bytes())
                          for n in ('vmlinux', 'init', 'kbox')]
    check_vmlinux(args, watch_points(kernel, init))
    names = {name: kernel['exports'][name] for name in CALLS}
    for line in (out/'System.map').read_text().splitlines():
        addr, kind, name = line.split()
        if name in ('fn_anon_pipe_read', 'fn_anon_pipe_write'):
            require(name not in names and kind.lower() == 't', 'ambiguous pipe symbol')
            names[name] = int(addr, 16)
    entry = init['entry']
    returned = init['exports']['fn_tr_syscall'] + 1
    require(box['entry'] == entry and box['exports']['fn_tr_syscall']+1 == returned,
            'expected identical ABI trampoline offsets')
    command = [str(ROOT/'build/k3vm'), '--control', '--uart-terminal', '--memory-limit',
               '134217728', '-s', '4000000000']
    for pc in [*names.values(), entry, returned]:
        command.extend(['--trace-pc', str(pc)])
    command.append(str(args.image))
    def fingerprints():
        return {name: hashlib.sha256((out/name).read_bytes()).hexdigest()
                for name in ('vmlinux', 'System.map', 'vmlinux.k3b', 'vmlinux.map.json',
                             'init.map.json', 'kbox.map.json')}
    hashes = fingerprints()
    trace = args.output/'instructions.log'
    (args.output/'command.json').write_text(json.dumps(command, indent=2)+'\n')
    master, slave = pty.openpty()
    saved = termios.tcgetattr(slave)
    try:
        with trace.open('wb') as err, (args.output/'guest.stdout').open('wb') as log:
            with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE, stderr=err,
                                  start_new_session=True,
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    result = interact(vm, master, log)
                finally:
                    if vm.poll() is None:
                        vm.kill()
        require(termios.tcgetattr(slave) == saved, 'terminal state changed')
    finally:
        os.close(master)
        os.close(slave)
    result['children'] = verify(trace, names, entry, returned)
    result['trace_pcs'] = names
    require(hashes == fingerprints(), 'inputs changed during execution')
    result['sha256'] = hashes
    (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    print('PASS: 6 children reaped, 5 execs, 1 failed exec, parent PID 1 resumed')


if __name__ == '__main__':
    try:
        main()
    except (OSError, KeyError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit('Linux processes: ' + str(exc))
