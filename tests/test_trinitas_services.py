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

from t27fs_media import check_v2, legacy_disk, pressure_disk

ROOT = Path(__file__).resolve().parents[1]
PROMPT = b'ksh$ '


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def exercise(vm, master, log, profile, token):
    deadline = time.monotonic() + 600

    def receive(shutdown=False, suffix=PROMPT):
        text = bytearray()
        while shutdown or not text.endswith(suffix):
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
        return bytes(text) if shutdown else bytes(text[:-len(suffix)])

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

    if token:
        require(b'T27FS: mounted /data (6561 sectors of 64 cells, v2)' in boot and
                b'kinit: invalid' not in boot, 'persistent guest mount or catalog restore failed')
        check_disk(run, ok, profile, token, shell)
    elif profile == 'activation':
        check_activation(run, ok)
    elif profile == 'watchdog':
        check_watchdog(run, ok, receive)
    elif profile in ('reexec', 'soft-reboot'):
        ok('kctl set-environment SESSION=before')
        if profile == 'reexec':
            ok('kctl start kstatd')
            status = run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
            ok('kctl daemon-reexec')
            run('kctl show-environment', b'SESSION=before\n')
            require(int(run('pid')) == shell and run('kctl status kstatd') == status,
                    'a supervised PID changed across manager exec')
            run('kctl service-log-level kstatd', b'info\n')
            require(b'kinit: reexecuted PID 1\n' in run('journalctl'), 'missing reexec event')
            ok('kctl stop kstatd')
        else:
            run('kctl soft-reboot', rb'Trinitas kinit \(PID 1\)\nTrinitas ksh \(PID \d+\)\n')
            require(int(run('pid')) != shell, 'soft reboot kept the same shell')
            run('kctl show-environment', b'')
        run('kctl whoami', b'console.service\n')
    else:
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
        if profile == 'management':
            check_management(run, ok)
        elif profile == 'overrides':
            os.write(master, b'run cat\rchild input\n\x04')
            require(receive() == b'run cat\nchild input\n', 'foreground process lost UART input')
            check_commands(run)
            check_overrides(run, ok)
        else:
            check_services(run, ok)

    if profile not in ('reexec', 'soft-reboot'):
        run('exit', rb'Trinitas ksh \(PID \d+\)\n')
        new_shell = int(run('pid'))
        require(new_shell > 1 and new_shell != shell, 'missing supervised shell restart')
        run('kctl status console', f'console.service active PID={new_shell}\n'.encode())
    if profile == 'restore':
        # Stop the emulator from the terminal, without Linux sync or halt.
        os.write(master, b'\x1d')
        receive(True)
        require(vm.wait(timeout=10) == 130, 'Ctrl-] did not interrupt K3VM')
        return
    os.write(master, b'kctl exit\r' if profile == 'management' else b'kctl halt\r')
    shutdown = receive(True)
    require(vm.wait(timeout=10) == 0 and b'status=halted' in shutdown,
            f'halt failed: {shutdown[-200:]!r}')


def disk_content(token):
    return (token + ' ' + token + '\n' + token + '\n').encode()


def check_disk(run, ok, profile, token, shell):
    run('pwd', b'/data\n')
    content = disk_content(token)
    if profile == 'upgrade':
        require(run('cat legacy/saved') == content, 'lost fragmented v1 file')
        ok('kctl log-level warning')
        ok('cp /bin/kbox /data/native')
        run('/data/native pid', rb'pid=[1-9]\d* ppid=' + str(shell).encode() + b'\n')
    elif profile == 'pressure':
        run('cat tail', b'last\n')
        ok('kctl log-level warning')
        ok('echo intact > anchor')
        # The real executable exceeds the fixture's remaining free space.
        run('cp /bin/ksh large', rb'cp: large: .*errno 28.*\n')
        run('echo $?', b'1\n')
        run('cat anchor', b'intact\n')
        run('run /data/large', b'run: execve -8\n')
        run('echo $?', b'126\n')
        ok('rm large')
        # 216 pre-existing records plus settings and anchor. Fill all 243.
        for first in range(0, 25, 9):
            ok('touch ' + ' '.join(f'f{i}' for i in range(first, min(25, first + 9))))
        run('kctl enable kstatd', rb'kinit: cannot commit .*\n')
        run('echo $?', b'2\n')
        run('kctl is-enabled kstatd', b'disabled\n')
        ok('rm f0')
        ok('kctl enable kstatd')
        run('kctl is-enabled kstatd', b'enabled\n')
        run('cat anchor', b'intact\n')
        run('cat tail', b'last\n')
    elif profile == 'create':
        # Larger than the entire v1 data area. Keep its executable mode.
        ok('cp /bin/kbox /data/native')
        ok('mkdir notes')
        ok(f'echo {token} {token} > notes/tmp')
        ok(f'echo {token} >> notes/tmp')
        ok('mv notes/tmp notes/saved')
        require(run('cat notes/saved') == content, 'cross-sector write')
        ok('touch /tmp/session')
        ok("echo '[Timer]' > /data/environment.timer")
        ok('echo OnActiveSec=2s >> /data/environment.timer')
        ok('kctl link /data/environment.timer')
        ok('cp /etc/kinit/services/uptime.service /tmp/override')
        ok("echo '# saved' >> /tmp/override")
        ok('kctl edit --full --stdin uptime < /tmp/override')
        ok('kctl mask uptime')
        ok('kctl set-property kstatd StartLimitBurst=123456')
        ok('kctl log-level warning')
        ok('kctl service-watchdogs no')
        ok('kctl enable kstatd')
        run('kctl is-active kstatd', b'inactive\n')
    elif profile == 'restore':
        require(run('cat notes/saved') == content, 'cold read lost native cells')
        require(b'session' not in run('ls /tmp'), 'tmpfs survived a cold boot')
        run('kctl is-enabled kstatd', b'enabled\n')
        run('kctl status kstatd', rb'kstatd\.service active PID=[1-9]\d*\n')
        require(b'StartLimitBurst=123456\n' in run('kctl show kstatd'), 'lost full-width property')
        run('kctl is-enabled uptime', b'masked\n')
        require(b'# saved' in run('kctl cat uptime'), 'missing saved edit')
        run('kctl service-watchdogs', b'no\n')
        run('kctl log-level', b'warning\n')
        run('kctl list-timers --all', rb'environment\.timer inactive -> environment\.service\n')
        ok('kctl disable --now kstatd')
        ok('kctl unmask uptime')
        ok('kctl revert uptime')
        ok('kctl set-default rescue.target')
        ok('echo short > notes/saved')
        ok('touch old')
        ok('mv notes/saved old')
        ok('touch notes/drop')
        ok('rm notes/drop')
    else:
        # Linux reads the on-disk T27X header and payload after two restarts.
        run('run /data/native pid', rb'pid=[1-9]\d* ppid=' + str(shell).encode() + b'\n')
        run('echo $?', b'0\n')
        run('./native id', b'uid=0 gid=0 euid=0 egid=0\n')
        run('run ./old', b'run: execve -13\n')
        run('echo $?', b'126\n')
        run('cat old', b'short\n')
        run('ls notes', b'')
        run('kctl get-default', rb'rescue\.target\n')
        run('kctl is-active rescue.target', b'active\n')
        run('kctl is-enabled kstatd', b'disabled\n')
        run('kctl is-active kstatd', b'inactive\n')
        run('kctl is-enabled uptime', b'disabled\n')
        require(b'# saved' not in run('kctl cat uptime'), 'reverted edit came back')


def check_activation(run, ok):
    def clock_ms():
        reply = run('ktimectl status', rb'.*Monotonic \(ms\): \d+\n')
        return int(reply.rsplit(b' ', 1)[1])

    def wait_until(due):
        # Commands take a variable number of guest ticks. Let an actual child
        # run until the poll is due, without relying on host sleep or VM speed.
        while clock_ms() < due:
            run('run pid', rb'pid=\d+ ppid=\d+\n')

    ok("echo '[Timer]' > /tmp/environment.timer")
    ok('echo OnActiveSec=100ms >> /tmp/environment.timer')
    ok('kctl link /tmp/environment.timer')
    run('kctl list-timers --all', rb'environment\.timer inactive -> environment\.service\n')
    ok('kctl start environment.timer')
    waiting = run('kctl list-timers', rb'environment\.timer waiting due ms=\d+ -> environment\.service\n')
    deadline = int(waiting.split(b'=')[1].split()[0])
    ok("echo '[Path]' > /tmp/environment.path")
    ok('echo PathExists=/tmp/trigger >> /tmp/environment.path')
    ok('kctl link /tmp/environment.path')
    wait_until(deadline)
    elapsed = run('kctl list-timers', rb'environment\.timer elapsed last ms=\d+ -> environment\.service\n')
    require(int(elapsed.split(b'=')[1].split()[0]) >= deadline, 'timer fired early')
    run('kctl is-active environment', b'active\n')
    ok('kctl stop environment')
    ok('kctl start environment.path')
    run('kctl list-paths', rb'environment\.path waiting PathExists=/tmp/trigger -> environment\.service\n')
    run('kctl is-active environment', b'inactive\n')
    ok('touch /tmp/trigger')
    wait_until(clock_ms() + 100)
    run('kctl is-active environment', b'active\n')
    run('kctl list-paths', rb'environment\.path waiting PathExists=/tmp/trigger last ms=\d+ -> environment\.service\n')
    require(run('journalctl -u environment').count(b'exit status 0\n') == 2, 'wrong activation count')
    ok('kctl stop environment.path')
    run('kctl list-paths', b'')
    print('Monotonic timer and statx path activation verified', flush=True)


def check_watchdog(run, ok, receive):
    ok('kctl service-watchdogs no')
    ok('kctl start kstatd')
    first = run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
    pid = first.split(b'=')[1].strip()
    ok('kctl set-property kstatd RestartUSec=0')
    ok('kctl set-property kstatd WatchdogUSec=300000')
    ok('kctl freeze kstatd')
    run('kctl status kstatd', rb'kstatd\.service active PID=' + pid + rb' stopped\n')
    ok('kctl service-watchdogs yes')
    alarm = b'kstatd: watchdog timeout PID ' + pid + b'\n'
    require(not receive(suffix=alarm), 'unexpected watchdog output')
    ok('kctl service-watchdogs no')
    run('run pid', rb'pid=\d+ ppid=\d+\n')
    second = run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
    require(first != second, 'watchdog failed to replace service')
    journal = run('journalctl -u kstatd')
    require(alarm in journal and b'exit status 137\n' in journal, 'missing watchdog evidence')
    ok('kctl stop kstatd')
    print('Missed heartbeat, actual SIGKILL and service restart verified', flush=True)


def check_management(run, ok):
    run('kctl list-machines', rb'[^\n]+ host k3 running units=\d+ failed=0\n')
    ok('kctl set-property kstatd Markers=needs-restart')
    ok('kctl enqueue-marked')
    run('kctl is-active kstatd', b'inactive\n')
    ok('kctl set-property kstatd Markers=needs-start')
    require(b'Markers=needs-start\n' in run('kctl show kstatd'), 'start marker missing')
    ok('kctl mask kstatd')
    run('kctl enqueue-marked', b'kinit: unit masked\n')
    ok('kctl unmask kstatd')
    ok('kctl enqueue-marked')
    run('kctl status kstatd', rb'kstatd\.service active PID=\d+\n')
    require(b'Markers=\n' in run('kctl show kstatd'), 'marker not consumed')
    run('kctl service-watchdogs', b'yes\n')
    ok('kctl service-watchdogs no')
    run('kctl service-watchdogs', b'no\n')
    ok('kctl service-watchdogs yes')
    run('kctl service-log-level kstatd', b'info\n')
    ok('kctl service-log-level kstatd 4')
    run('kctl service-log-level kstatd', b'warning\n')
    ok('kctl service-log-target kstatd null')
    run('kctl service-log-target kstatd', b'null\n')
    run('kctl service-log-target console', rb'kinit: .*log control\n')
    require(b'kstatd: snapshot published\n' in run('journalctl -u kstatd'), 'no daemon record')
    ok('kctl set-property kstatd Markers=needs-stop')
    ok('kctl enqueue-marked')
    run('kctl is-active kstatd', b'inactive\n')
    print('Local machine, queued operations and live daemon log control verified', flush=True)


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


def verify_trace(rows, names, profile):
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
    if profile in ('create', 'restore', 'verify', 'pressure', 'upgrade'):
        require(kernel < hits['vmlinux.fn_init_mount'][0][0] <
                hits['vmlinux.fn_init_chdir'][0][0] < init, 'invalid disk mount order')
        for symbol in ['init.fn_km_preferences'] + (['init.fn_km_save'] if profile != 'verify' else []):
            require(any(step > init and owner == manager for step, owner in hits[symbol]),
                    f'missing PID 1 fetch for {symbol}')
    if profile in ('reexec', 'soft-reboot'):
        require(len(hits['vmlinux.fn_start_kernel']) == 1, 'kernel restarted')
        exec_step, owner = hits['init.fn_km_exec_init'][0]
        require(owner == manager and exec_step > init, 'wrong exec caller')
        launches = [(step, space) for step, space in hits['init.fn_tr_linux_start']
                    if step > exec_step and space and space != manager]
        require(launches, 'no new manager address space after exec')
        step, replacement = launches[0]
        if profile == 'reexec':
            require(any(when > step and space == replacement
                        for when, space in hits['init.fn_km_restore']), 'missing state restore')
        require(any(when > step and space == replacement
                    for when, space in hits['init.fn_km_dispatch']), 'missing replacement dispatch')
        return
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

    if profile == 'verify':
        # Match two execve -> kernel_read -> start_thread -> user handoffs.
        # Other programs can hit the same PC, but not in the new ASIDs.
        launches = {}
        for step, space in hits['kbox.fn_tr_linux_start']:
            if not space or space == manager or space in sessions:
                continue
            calls = [t for t, _ in hits['vmlinux.fn_sys_execve'] if init < t < step]
            if not calls:
                continue
            last = calls[-1]
            reads = [t for t, _ in hits['vmlinux.fn_kernel_read'] if last < t < step]
            if reads and any(reads[-1] < t < step for t, _ in hits['vmlinux.fn_k3_start_thread']):
                launches[last] = space
        require(len(launches) == 2 and len(set(launches.values())) == 2,
                f'expected two distinct native T27X handoffs, saw {launches}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, default=ROOT/'build/trinity/units')
    parser.add_argument('--output', type=Path, required=True)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--overrides', dest='profile', action='store_const', const='overrides',
                       help='exercise runtime edits and reload hooks')
    modes.add_argument('--management', dest='profile', action='store_const', const='management',
                       help='exercise queued actions, live daemon controls and system exit')
    modes.add_argument('--activation', dest='profile', action='store_const', const='activation',
                       help='exercise monotonic timers and path activation')
    modes.add_argument('--watchdog', dest='profile', action='store_const', const='watchdog',
                       help='freeze a reporting daemon and verify timeout and restart')
    modes.add_argument('--reexec', dest='profile', action='store_const', const='reexec',
                       help='verify PID 1 exec and preservation of live control channels')
    modes.add_argument('--soft-reboot', dest='profile', action='store_const', const='soft-reboot',
                       help='verify a fresh userspace without another kernel entry')
    modes.add_argument('--disk', dest='profile', action='store_const', const='disk',
                       help='verify one persistent T27 disk across three independent Linux boots')
    modes.add_argument('--disk-upgrade', dest='profile', action='store_const', const='upgrade',
                       help='migrate a fragmented v1 disk and install a native program')
    modes.add_argument('--disk-full', dest='profile', action='store_const', const='pressure',
                       help='exercise data and catalog exhaustion, rollback and reuse')
    args = parser.parse_args()
    if args.profile in ('disk', 'pressure', 'upgrade'):
        args.output.mkdir(parents=True)
        token = secrets.token_hex(22)
        disk = args.output/'data.k3d'
        if args.profile == 'pressure':
            pressure_disk(disk)
        elif args.profile == 'upgrade':
            legacy_disk(disk, disk_content(token))
        phases = ('create', 'restore', 'verify') if args.profile == 'disk' else (args.profile,)
        for phase in phases:
            boot_vm(args.workdir, args.output/phase, phase, disk, token)
    else:
        boot_vm(args.workdir, args.output, args.profile)


def boot_vm(workdir, output, profile, disk=None, token=None):
    out = workdir/'out'
    image = out/'vmlinux.k3b'
    output.mkdir(parents=True)
    command = [str(ROOT/'build/k3vm'), '--control', '--uart-terminal',
               '--memory-limit', '134217728', '-s', '4000000000']
    if disk:
        command += ['--disk', str(disk)]
    names = {}
    programs = [('vmlinux', ('fn_start_kernel',)),
                ('init', ('fn_tr_linux_start', 'fn_km_dispatch')),
                ('ksh', ('fn_tr_linux_start', 'fn_kc_run'))]
    if profile == 'verify':
        programs.append(('kbox', ('fn_tr_linux_start',)))
    for program, labels in programs:
        if disk and program == 'vmlinux':
            labels += ('fn_init_mount', 'fn_init_chdir')
            if profile != 'verify':
                labels += ('fn_vfs_rename',)
            else:
                labels += ('fn_sys_execve', 'fn_kernel_read', 'fn_k3_start_thread')
        if disk and program == 'init':
            labels += ('fn_km_preferences',)
            if profile != 'verify':
                labels += ('fn_km_save',)
        if program == 'init' and profile in ('reexec', 'soft-reboot'):
            labels += ('fn_km_exec_init',)
            if profile == 'reexec':
                labels += ('fn_km_restore',)
        symbols = json.loads((out/(program+'.map.json')).read_bytes())['exports']
        for label in labels:
            names[program + '.' + label] = symbols[label]
            command += ['--trace-pc', str(symbols[label])]
    command.append(str(image))
    evidence = dict(sha256=hashlib.sha256(image.read_bytes()).hexdigest(), addresses=names)
    (output/'inputs.json').write_text(json.dumps(evidence, indent=2) + '\n')
    master, slave = pty.openpty()
    trace = output/'trace.log'
    try:
        with trace.open('wb') as err, (output/'uart.log').open('wb') as log:
            with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE, stderr=err,
                                  start_new_session=True,
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    exercise(vm, master, log, profile, token)
                finally:
                    if vm.poll() is None:
                        vm.kill()
    finally:
        os.close(master)
        os.close(slave)
    require(hashlib.sha256(image.read_bytes()).hexdigest() == evidence['sha256'], 'image changed')
    verify_trace(trace.read_text(), names, profile)
    if disk:
        media = disk.read_bytes()
        check_v2(media, disk_content(token) if profile == 'upgrade' else None)
        digest = hashlib.sha256(media).hexdigest()
        (output/'disk.sha256').write_text(digest + '\n')
    stop = 'terminal interrupt' if profile == 'restore' else 'Linux halt'
    print(f'Trinitas service VM test passed ({profile or "basic"}), including {stop}', flush=True)


if __name__ == '__main__':
    main()
