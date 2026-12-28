#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise the Trinitas service manager through a real Linux UART session."""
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
import termios
import time

ROOT = Path(__file__).resolve().parents[1]
PROMPT = b'ksh$ '


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def exercise(vm, master, log, overrides):
    deadline = time.monotonic() + 600

    def receive(shutdown=False):
        text = bytearray()
        while shutdown or not text.endswith(PROMPT):
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([vm.stdout], [], [], remaining)[0]:
                raise TimeoutError(f'UART stalled at {text[-200:]!r}')
            chunk = os.read(vm.stdout.fileno(), 8192)
            if not chunk:
                require(shutdown, f'VM exited at {text[-200:]!r}')
                break
            text.extend(chunk)
            log.write(chunk)
            log.flush()
            for bad in (b'Kernel panic', b'WARNING: CPU:', b'BUG:', b'supervisor failure'):
                require(bad not in text, str(text[-500:]))
        return bytes(text) if shutdown else bytes(text[:-len(PROMPT)])

    def run(line, pattern=None):
        os.write(master, line.encode() + b'\r')
        echo, sep, result = receive().partition(b'\n')
        require(sep and echo == line.encode(), f'{line}: invalid echo {echo!r}')
        if pattern is not None:
            require(re.fullmatch(pattern, result, re.S), f'{line}: {result!r}')
        return result

    def ok(line):
        run(line, b'')
        run('echo $?', b'0\n')

    boot = receive()
    require(boot.startswith(b'Linux version 6.18.67 ') and
            b'Run /init as init process\nTrinitas kinit (PID 1)\n' in boot,
            'missing native /init handoff')
    shell = int(run('pid'))
    require(shell > 1 and f'Trinitas ksh (PID {shell})'.encode() in boot, 'no child shell')
    run('kctl status console', f'console.service active PID={shell}\n'.encode())
    run('run pid', rb'pid=\d+ ppid=' + str(shell).encode() + b'\n')
    run('kctl whoami', b'console.service\n')
    run('kctl get-default', b'multi-user.target\n')
    run('kctl list-dependencies graphical.target', rb'.*console\.service\n.*kwm\.service\n.*graphical\.target\n')
    run('kctl is-system-running', b'running\n')
    run('kanalyze time', rb'kinit entered at \d+ ms, default target reached at \d+ ms, userspace \d+ ms\n')
    ok('kanalyze verify')
    print('Linux, PID 1, child shell, delegated job control and IPC verified', flush=True)

    # Burst reads must leave the next input in the UART for the actual
    # foreground consumer, even when host input arrives in a single write.
    for burst, expected in (
            (b'echo editX\x7fed\r', b'edited\n'),
            (b'wc\r\na b\r\n\x04', b'1 2 4\n'),
            (b'cat\r\x03', b'^C\n')):
        require(os.write(master, burst) == len(burst), 'short input burst')
        require(receive().partition(b'\n')[2] == expected, f'wrong output for {burst!r}')
    run('echo $?', b'130\n')
    burst_line = 'a' * 63 + ' ' + 'b' * 63
    run('echo ' + burst_line, burst_line.encode() + b'\n')
    if overrides:
        os.write(master, b'run cat\rchild input\n\x04')
        require(receive() == b'run cat\nchild input\n', 'foreground process lost UART input')
        check_commands(run)
        check_overrides(run, ok)
    else:
        check_services(run, ok)
    run('exit', rb'Trinitas ksh \(PID \d+\)\n')
    new_shell = int(run('pid'))
    require(new_shell > 1 and new_shell != shell, 'missing supervised shell restart')
    run('kctl status console', f'console.service active PID={new_shell}\n'.encode())
    os.write(master, b'kctl halt\r')
    shutdown = receive(True)
    require(vm.wait(timeout=10) == 0 and b'status=halted' in shutdown,
            f'halt failed: {shutdown[-200:]!r}')


def check_commands(run):
    commands = {b'kctl', b'journalctl', b'krun', b'kanalyze', b'klog', b'khostctl', b'ktimectl'}
    retired = {b'systemctl', b'systemd-run', b'systemd-analyze', b'systemd-cat',
               b'hostnamectl', b'timedatectl'}
    for line in ('help', 'kctl --help'):
        words = set(run(line).split())
        require(commands <= words and not retired & words, f'{line}: wrong service names')
    run('systemctl status console', b'kutils: native applet unavailable\n')
    run('echo $?', b'3\n')
    run('khostctl status', rb'Hostname: [^\n]+\nKernel: Linux 6\.18\.67\nArchitecture: k3\n')
    run('ktimectl status', rb'Realtime \(epoch seconds\): \d+\nNanoseconds: \d+\nMonotonic \(ms\): \d+\n')
    run('krun', rb'kinit: usage: krun .*\n')


def check_services(run, ok):
    token = secrets.token_hex(8)
    ok('kctl set-environment TEST=' + token)
    run('kctl show-environment', b'TEST=' + token.encode() + b'\n')
    run('kctl start environment', b'TEST=' + token.encode() + b'\n')
    ok('kctl unset-environment TEST')
    run('kctl show-environment', b'')
    ok('echo ' + token + ' > /tmp/log')
    ok('klog < /tmp/log')
    require(b'console: ' + token.encode() in run('journalctl -u console'), 'journal lost record')
    ok('kctl mask uptime')
    run('kctl start uptime', b'kinit: unit masked\n')
    run('echo $?', b'2\n')
    ok('kctl unmask uptime')
    run('kctl start uptime', rb'up .*load average: .*\n')
    run('kctl is-active uptime.service', b'active\n')
    run('journalctl -u uptime', rb'.*started PID \d+\n.*exit status 0\n')
    ok('kctl stop uptime')
    run('kctl is-active uptime', b'inactive\n')
    run('echo $?', b'3\n')
    print('Unit files, service environment, journal and oneshot reaping verified', flush=True)

    ok('kctl enable --now kstatd')
    run('kctl is-enabled kstatd', b'enabled\n')
    first = run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
    pid = int(first.partition(b'=')[2])
    run('cat /run/kstat', f'pid={pid}\n'.encode() + rb'uptime=\d+\nprocesses=\d+\nfree=\d+\nunit=\d+\n')
    require(f'ready PID {pid}'.encode() in run('journalctl -u kstatd'), 'missing readiness')
    ok('kctl freeze kstatd')
    run('kctl status kstatd', rb'.* stopped\n')
    ok('kctl thaw kstatd')
    ok('kctl restart kstatd')
    second = run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
    require(first != second, 'service did not change PID on restart')
    ok('kctl disable --now kstatd')
    run('kctl is-active kstatd', b'inactive\n')
    run('kctl add-wants basic.target multi-user.target', rb'kinit: .*cycle.*\n')
    ok('kctl daemon-reload')
    run('kctl suspend', rb'kinit: .*sleep.*\n')
    run('echo $?', b'2\n')
    print('Background daemon, freeze/thaw, restart, stop and failed transaction verified', flush=True)


def check_overrides(run, ok):
    unit = ['[Unit]', 'Description=Runtime stats', 'After=basic.target',
            '[Service]', 'Type=notify', 'ExecStart=/bin/kbox kstatd',
            'ExecReload=/bin/kbox pid', '[Install]', 'WantedBy=multi-user.target']
    for i, line in enumerate(unit):
        ok("echo '" + line + "' " + ('>>' if i else '>') + ' /tmp/stats')
    ok('kctl edit --full --stdin kstatd < /tmp/stats')
    require(run('kctl cat kstatd') == ('\n'.join(unit) + '\n').encode(), 'override content')
    ok('kctl start kstatd')
    before = run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
    run('kctl reload kstatd', rb'pid=\d+ ppid=1\n')
    require(run('kctl status kstatd') == before, 'reload replaced service')
    ok('echo bad > /tmp/stats')
    run('kctl edit --full --stdin kstatd < /tmp/stats', rb'.*kinit: .*')
    run('echo $?', b'2\n')
    require(b'ExecReload=' in run('kctl cat kstatd'), 'failed edit replaced good overlay')
    ok('kctl revert kstatd')
    require(b'ExecReload=' not in run('kctl cat kstatd'), 'override remained')
    run('kctl reload kstatd', rb'kinit: active ExecReload hook required\n')
    run('echo $?', b'2\n')
    ok('kctl stop kstatd')
    ok('kctl clean kstatd')
    run('shutdown -r later', rb'kinit: usage: shutdown .*')
    run('echo $?', b'2\n')
    print('Runtime edit, reload helper, rollback, revert and cleanup verified', flush=True)


def verify_trace(rows, names):
    # All T27X programs share a virtual base. A matching PC in the
    # wrong address space is not evidence of execution of that symbol.
    hits = {key: [] for key in names}
    for match in re.finditer(r'fetched=(\d+) pc=(\d+) next=\d+ after_asid=(\d+) after_mode=(\w+)', rows):
        step, pc, asid = (int(match[i]) for i in (1, 2, 3))
        for key, address in names.items():
            expected = 'kernel' if key.startswith('vmlinux.') else 'user'
            if address == pc and expected == match[4]:
                hits[key].append((step, asid))
    for key in hits:
        require(hits[key], f'missing fetch for {key}')
    kernel = hits['vmlinux.fn_start_kernel'][0][0]
    init, manager = hits['init.fn_tr_linux_start'][0]
    require(manager and kernel < init, 'invalid Linux handoff')
    sessions = set()
    for call, client in hits['ksh.fn_kc_run']:
        if not client or client == manager:
            continue
        entered = any(init < step < call and space == client
                      for step, space in hits['ksh.fn_tr_linux_start'])
        served = any(step > call and space == manager
                     for step, space in hits['init.fn_km_dispatch'])
        if entered and served:
            sessions.add(client)
    require(len(sessions) >= 2, 'missing distinct original and restarted shell address spaces')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, default=ROOT/'build/trinity/units')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--overrides', action='store_true', help='exercise runtime edits and reload hooks')
    args = parser.parse_args()
    out = args.workdir/'out'
    image = out/'vmlinux.k3b'
    args.output.mkdir(parents=True)
    command = [str(ROOT/'build/k3vm'), '--control', '--uart-terminal',
               '--memory-limit', '134217728', '-s', '4000000000']
    names = {}
    for program, labels in (('vmlinux', ('fn_start_kernel',)),
                            ('init', ('fn_tr_linux_start', 'fn_km_dispatch')),
                            ('ksh', ('fn_tr_linux_start', 'fn_kc_run'))):
        symbols = json.loads((out/(program+'.map.json')).read_bytes())['exports']
        for label in labels:
            names[program + '.' + label] = symbols[label]
            command += ['--trace-pc', str(symbols[label])]
    command.append(str(image))
    evidence = dict(sha256=hashlib.sha256(image.read_bytes()).hexdigest(), addresses=names)
    (args.output/'inputs.json').write_text(json.dumps(evidence, indent=2) + '\n')
    master, slave = pty.openpty()
    trace = args.output/'trace.log'
    try:
        with trace.open('wb') as err, (args.output/'uart.log').open('wb') as log:
            with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE, stderr=err,
                                  start_new_session=True,
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    exercise(vm, master, log, args.overrides)
                finally:
                    if vm.poll() is None:
                        vm.kill()
    finally:
        os.close(master)
        os.close(slave)
    require(hashlib.sha256(image.read_bytes()).hexdigest() == evidence['sha256'], 'image changed')
    verify_trace(trace.read_text(), names)
    print('Trinitas service VM test passed, including shell respawn and Linux halt')


if __name__ == '__main__':
    main()
