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
         'fn_sys_getppid', 'fn_sys_getpid', 'fn_start_kernel', 'start',
         'fn_sys_pipe', 'fn_sys_clone', 'fn_sys_dup3')


def interact(vm, master, log, challenge):
    deadline = time.monotonic() + 600
    uart = bytearray()

    def receive():
        left = deadline - time.monotonic()
        if left <= 0 or not select.select([vm.stdout], [], [], left)[0]:
            raise TimeoutError('no response from guest')
        chunk = os.read(vm.stdout.fileno(), 8192)
        if not chunk:
            raise ValueError(f'VM stopped before returning to ksh (exit {vm.wait(timeout=10)})')
        log.write(chunk)
        log.flush()
        uart.extend(chunk)
        for error in (b'Kernel panic', b'WARNING: CPU:', b'BUG:', b'K3 user fault'):
            require(error not in uart, 'guest reported ' + error.decode())

    def run(cmd, keys=b""):
        offset = len(uart)
        data = cmd + b'\r' + keys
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
    result = challenge(run)
    require(run(b'pid') == b'1\n', 'parent did not resume')
    os.write(master, b'\x1d')
    vm.wait(timeout=10)
    trailer = vm.stdout.read()
    log.write(trailer)
    stopped = re.fullmatch(rb'status=running steps=(\d+) pc=(\d+)\n', trailer)
    require(vm.returncode == 130 and stopped, 'expected a live Linux console')
    result['instructions'] = int(stopped[1])
    return result


def process_commands(run):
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
    nested = re.fullmatch(rb'pid=(\d+) ppid=(\d+)\n', run(b'run pipe pid -- cat'))
    require(nested and int(nested[1]) > 1 and int(nested[2]) > 1 and
            nested[1] != nested[2], 'wrong producer or consumer PID')
    require(run(b'run pipe echo ' + token + b' -- grep ' + token) == token + b'\n' and
            run(b'echo $?') == b'0\n', 'pipe did not transfer the challenge')
    require(not run(b'run pipe echo ' + token + b' -- grep missing') and
            run(b'echo $?') == b'1\n', 'lost the consumer exit status')
    return dict(pid=int(match[1]), token=token.decode(),
                producer=int(nested[1]), consumer=int(nested[2]))


def verify_pipeline(event):
    sub = event['pipeline']
    for name in ('fn_kernel_clone', 'fn_copy_thread', 'fn_k3_copy_image', 'fn_sys_dup3',
                 'fn_sys_wait4', 'fn_kernel_wait4', 'fn_sys_exit', 'fn_do_exit', 'fn_release_task'):
        require(len(sub[name]) == 2, 'expected both tasks to reach ' + name)
    require(event['fn_k3_start_thread'] < event['fn_sys_pipe'] < event['fn_sys_clone'] <
            sub['fn_kernel_clone'][1] < sub['fn_copy_thread'][1] <
            sub['fn_k3_copy_image'][1] < sub['fn_sys_dup3'][0], 'bad clone sequence')
    require(sub['fn_sys_dup3'][0] < sub['fn_anon_pipe_write'][0] < sub['fn_sys_exit'][0] and
            any(sub['fn_sys_dup3'][0] < step < sub['fn_release_task'][0]
                for step in sub['fn_anon_pipe_read']),
            'no redirected pipe traffic')
    require(all(x < y < z for x, y, z in zip(sub['fn_sys_wait4'], sub['fn_kernel_wait4'],
                                             sub['fn_release_task'])) and
            sub['fn_sys_exit'][0] < sub['fn_do_exit'][0] < sub['fn_release_task'][0] <
            sub['fn_sys_exit'][1] < sub['fn_do_exit'][1] < sub['fn_release_task'][1] <
            event['parent_return'], 'nested process was not reaped before its consumer exited')


def verify(path, names, entry, returned):
    by_pc = {address: name for name, address in names.items()}
    events = []
    users = []
    pipe = None
    current = None
    calls = {}
    boot = []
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
                require(boot == ['start', 'fn_start_kernel'], 'incomplete kernel entry trace')
                if pc == entry:
                    users.append(asid)
                    if current is not None:
                        current['exec_asid'] = asid
                elif current is not None and asid != users[0] and 'exec_asid' not in current:
                    current['fork_asid'] = asid
                elif current is not None and 'fn_sys_clone' in current and asid not in (
                        users[0], current['exec_asid']):
                    current['clone_asid'] = asid
                # The producer can exit before PID 1 even returns from
                # fork. Its release alone does not complete the outer wait.
                elif current is not None and asid == users[0] and len(
                        calls.get('fn_release_task', ())) == (2 if 'pipeline' in current else 1):
                    current['parent_return'] = step
                    current = None
                continue
            require(asid == 0 and fields['after_mode'] == 'kernel', 'bad kernel entry')
            name = by_pc[pc]
            if name in ('start', 'fn_start_kernel'):
                boot.append(name)
            if name == 'fn_sys_pipe2':
                require(pipe is None and current is None, 'unexpected pipe creation')
                pipe = step
            if name == 'fn_sys_fork':
                require(current is None and pipe, 'unreaped child or missing exec pipe')
                current = {'fn_sys_pipe2': pipe}
                calls = {}
                pipe = None
                events.append(current)
            if current is not None:
                current.setdefault(name, step)
                calls.setdefault(name, []).append(step)
                if name == 'fn_sys_pipe':
                    current['pipeline'] = calls
    require(len(users) == 9 and len(events) == 9 and current is None, 'incomplete process trace')
    for i, event in enumerate(events):
        chain = ['fn_sys_fork', 'fn_kernel_clone', 'fn_copy_thread', 'fn_k3_copy_image',
                 'fn_sys_execve', 'fn_sys_exit', 'fn_do_exit', 'parent_return']
        require(all(event[x] < event[y] for x, y in zip(chain, chain[1:])), 'bad child lifecycle')
        require(event['fn_sys_wait4'] < event['fn_kernel_wait4'] <
                event['fn_release_task'] < event['parent_return'] and
                event['fn_do_exit'] < event['fn_release_task'], 'wait did not reap the child')
        require(event['fork_asid'] != users[0], 'fork shares parent ASID')
        require(event['fn_anon_pipe_read'] < event['fn_sys_wait4'], 'no parent pipe read')
        if i != 5:
            require(event['exec_asid'] not in (event['fork_asid'], users[0]) and
                    event['fn_sys_execve'] < event['fn_do_close_on_exec'] <
                    event['fn_k3_start_thread'] < event['fn_sys_exit'],
                    'exec failed to replace address space')
            if i == 1:
                for call in ('getuid', 'getgid', 'geteuid', 'getegid'):
                    require(event['fn_k3_start_thread'] < event['fn_sys_' + call] <
                            event['fn_sys_exit'], 'missing child credential call')
            if i >= 6:
                require(event['clone_asid'] not in (users[0], event['exec_asid']),
                        'shared pipeline address space')
                verify_pipeline(event)
        else:
            require('exec_asid' not in event and 'fn_k3_start_thread' not in event,
                    'failed exec changed address space')
            require(event['fn_sys_execve'] < event['fn_anon_pipe_write'] < event['fn_sys_exit'],
                    'no child exec error on pipe')
    return events


def process_symbols(out, kernel, calls=CALLS):
    names = {name: kernel['exports'][name] for name in calls}
    seen = set()
    for line in (out/'System.map').read_text().splitlines():
        addr, kind, name = line.split()
        if name in ('fn_anon_pipe_read', 'fn_anon_pipe_write'):
            names[name] = int(addr, 16)
        if name in names:
            require(name not in seen and kind.lower() == 't' and int(addr, 16) == names[name],
                    'ambiguous or mismatched System.map entry for ' + name)
            seen.add(name)
    require(seen == set(calls) | {'fn_anon_pipe_read', 'fn_anon_pipe_write'},
            'missing process symbols')
    require(len(names) == len(set(names.values())), 'ambiguous process trace addresses')
    return names


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True, help='Kbuild output directory')
    parser.add_argument('--output', type=Path, required=True, help='new validation directory')
    suite = parser.add_mutually_exclusive_group()
    suite.add_argument('--jobs', action='store_true', help='exercise kernel job control')
    suite.add_argument('--redirect', action='store_true', help='exercise file redirection')
    suite.add_argument('--knet', action='store_true', help='exercise native IPv4 loopback')
    args = parser.parse_args()
    calls, challenge = CALLS, process_commands
    if args.jobs:
        from linux_job_probe import JOB_CALLS, job_commands, verify_jobs
        calls, challenge = CALLS + JOB_CALLS, job_commands
    if args.redirect:
        from linux_redirect_probe import REDIRECT_CALLS, redirect_commands, verify_redirects
        calls, challenge = CALLS + REDIRECT_CALLS, redirect_commands
    out = args.out
    args.image = out/'vmlinux.k3b'
    args.vmlinux = out/'vmlinux'
    args.map = out/'vmlinux.map.json'
    args.output.mkdir(parents=True)
    kernel, init, box = [json.loads((out/(n+'.map.json')).read_bytes())
                          for n in ('vmlinux', 'init', 'kbox')]
    check_vmlinux(args, watch_points(kernel, init))
    names = process_symbols(out, kernel, calls)
    if args.knet:
        from linux_knet_probe import knet_commands, knet_symbols, raw_probe_disk, verify_knet
        challenge = knet_commands
        names.update(knet_symbols(out, init, box))
    entry = init['entry']
    returned = init['exports']['fn_tr_syscall'] + 1
    require(box['entry'] == entry and box['exports']['fn_tr_syscall']+1 == returned,
            'expected identical ABI trampoline offsets')
    command = [str(ROOT/'build/k3vm'), '--control', '--uart-terminal', '--memory-limit',
               '134217728', '-s', '4000000000']
    for pc in [*names.values(), entry, returned]:
        command.extend(['--trace-pc', str(pc)])
    if args.knet:
        command.extend(['--disk', str(raw_probe_disk(out.resolve().parent, args.output.resolve()))])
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
                    result = interact(vm, master, log, challenge)
                finally:
                    if vm.poll() is None:
                        vm.kill()
        require(termios.tcgetattr(slave) == saved, 'terminal state changed')
    finally:
        os.close(master)
        os.close(slave)
    if args.knet:
        result['network_trace'] = verify_knet(trace, names, result['instructions'])
    elif args.redirect:
        result['redirect_trace'] = verify_redirects(trace, names, entry, returned)
    elif args.jobs:
        result['job_trace'] = verify_jobs(trace, names, entry, returned)
    else:
        result['children'] = verify(trace, names, entry, returned)
    result['trace_pcs'] = names
    require(hashes == fingerprints(), 'inputs changed during execution')
    result['sha256'] = hashes
    (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    if args.knet:
        print('PASS: Trinitas ping, IPv4/ICMP loopback, raw packets and isolation')
        return
    if args.redirect:
        print('PASS: ordered file redirects, append, stderr, exec and background pipes')
        return
    if args.jobs:
        print('PASS: native pipelines, job stops, resumes, group signals and reaping')
        return
    print('PASS: 9 children and 3 producers reaped, 8 execs, 1 failed exec, PID 1 resumed')


if __name__ == '__main__':
    try:
        main()
    except (OSError, KeyError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit('Linux processes: ' + str(exc))
