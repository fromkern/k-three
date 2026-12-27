#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Boot the linked native Linux image and challenge PID 1 over a real PTY."""
import argparse
from collections import Counter
import filecmp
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
import tempfile
import termios
import time

ROOT = Path(__file__).resolve().parents[1]
PROMPT = b'ksh$ '
KERNEL = ('start', 'fn_start_kernel', 'fn_kernel_execve', 'fn_k3_start_thread',
          'fn_k3_enter_user', 'fn_k3_restore_user', 'kernel_trap_entry',
          'fn_k3_dispatch_linux_syscall', 'fn_sys_getpid', 'fn_sys_read',
          'fn_sys_write', 'fn_sys_open', 'fn_sys_close', 'fn_sys_newuname',
          'fn_sys_sysinfo', 'fn_sys_chdir', 'fn_sys_getcwd', 'fn_sys_getdents',
          'fn_iterate_dir', 'fn_dcache_readdir', 'fn_k3_sys_hwprobe',
          'fn_sys_mkdir', 'fn_sys_utimensat', 'fn_sys_unlink', 'fn_sys_rename',
          'fn_sys_rmdir', 'fn_sys_statx', 'fn_sys_ftruncate')
USER = ('fn_tr_linux_start', 'fn_tr_entry_call', 'fn_ki_boot_init_console',
        'fn_ki_boot_ack', 'fn_ksh_console_open', 'fn_ksh_console_run',
        'fn_ksh_parse', 'fn_ku_app', 'fn_ku_text', 'fn_kfetch_run',
        'fn_tr_uname', 'fn_tr_sysinfo', 'fn_ksh_ls', 'fn_ksh_pwd', 'fn_ksh_cd',
        'fn_tr_chdir', 'fn_tr_getcwd', 'fn_tr_getdents', 'fn_ku_uname',
        'fn_ku_free', 'fn_ku_uptime', 'fn_tr_hwprobe', 'fn_ksh_files',
        'fn_ksh_long_entry', 'fn_tr_mkdir', 'fn_tr_touch_now', 'fn_tr_unlink',
        'fn_tr_rename', 'fn_tr_rmdir', 'fn_tr_stat_at', 'fn_tr_ftruncate')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def ram_accounting(uart, limit):
    ram = re.search(rb'^K3 RAM: (\d+) T27 cells, (\d+) pages, VM backing '
                    rb'(\d+)/(\d+) host bytes$', uart, re.M)
    linux = re.search(rb'^Memory: (\d+)K/(\d+)K available', uart, re.M)
    require(ram and linux, 'missing Linux or MMIO RAM accounting')
    cells, pages, used, budget = map(int, ram.groups())
    available, total = map(int, linux.groups())
    require(cells == pages * 729 and 0 < available <= total == cells // 1024,
            'inconsistent Linux page or storage-cell counts')
    require(27 * cells <= used <= budget == limit, 'inconsistent VM memory budget')
    return dict(cells=cells, pages=pages, linux_total_k=total, linux_available_k=available,
                host_limit=budget, host_used_after_provisioning=used)


def watch_points(kernel, init):
    names = {key: kernel['exports'][key] for key in KERNEL}
    names.update({key: init['exports'][key] for key in USER})
    names['init_entry'] = init['entry']
    names['syscall'] = init['exports']['fn_tr_syscall']
    names['syscall_return'] = names['syscall'] + 1
    require(names['start'] == kernel['entry'] and names['init_entry'] == init['exports']['start'],
            'unexpected executable entry')
    require(len(set(names.values())) == len(names), 'ambiguous trace addresses')
    return names


def verify_trace(trace, names, executed):
    """Match post-instruction trap context and user returns against both link maps."""
    reports = []
    by_pc = {address: name for name, address in names.items()}
    last = 0
    first = {}
    counts = Counter()
    asid = None
    syscall = None
    with trace.open() as stream:
        for line in stream:
            fields = dict(item.split('=', 1) for item in line.split())
            step = int(fields['fetched'])
            require(last < step <= executed, 'non-monotone or truncated execution')
            last = step
            key = by_pc[int(fields['pc'])]
            first.setdefault(key, step)
            counts[key] += 1
            if key in ('fn_kfetch_run', 'fn_ku_uname', 'fn_ku_uptime', 'fn_ku_free'):
                reports.append([key])
            if key in ('fn_tr_uname', 'fn_sys_newuname', 'fn_tr_sysinfo', 'fn_sys_sysinfo',
                       'fn_tr_hwprobe', 'fn_k3_sys_hwprobe'):
                require(reports, 'unexpected query outside a report')
                reports[-1].append(key)
            mode, space = fields['after_mode'], int(fields['after_asid'])
            if key == 'init_entry':
                asid = space
                require(space > 0 and counts[key] == 1, 'bad user entry or restarted init')
            if key in KERNEL or key == 'syscall':
                require(mode == 'kernel' and space == 0, f'{key} outside supervisor ASID')
            else:
                require(mode == 'user' and space == asid, f'{key} outside init ASID')
            if key == 'syscall':
                require(syscall is None and int(fields['next']) == names['kernel_trap_entry'],
                        'syscall did not enter the Linux trap vector')
                syscall = step
            if key == 'syscall' or (key == 'kernel_trap_entry' and fields.get('code') == '0'
                                    and fields.get('reason') == 'explicit'):
                require(fields.get('reason') == 'explicit' and fields.get('code') == '0'
                        and int(fields['saved_pc']) == names['syscall_return'],
                        'wrong saved syscall PC or reason')
                if key == 'kernel_trap_entry':
                    require(step == syscall + 1, 'trap entry did not follow the user TRAP')
                    counts['user_traps'] += 1
            if key == 'fn_k3_dispatch_linux_syscall':
                require(syscall and counts['user_traps'] == counts[key],
                        'dispatch without a matching user trap')
            if key == 'syscall_return':
                require(syscall and counts[key] == counts['fn_k3_dispatch_linux_syscall'],
                        'return without Linux dispatch')
                syscall = None
    chain = ('start', 'fn_start_kernel', 'fn_kernel_execve', 'fn_k3_start_thread',
             'fn_k3_enter_user', 'fn_k3_restore_user', 'init_entry', 'fn_tr_linux_start',
             'fn_tr_entry_call', 'fn_ki_boot_init_console', 'syscall',
             'fn_k3_dispatch_linux_syscall', 'fn_sys_getpid', 'syscall_return',
             'fn_ki_boot_ack', 'fn_ksh_console_open', 'fn_ksh_console_run',
             'fn_ksh_parse', 'fn_ku_app', 'fn_ku_text')
    require(first.keys() == names.keys() and first.get('start') == 1,
            f'missing trace points {names.keys() - first.keys()}')
    for name in ('chdir', 'getcwd', 'getdents'):
        wrapper, handler = 'fn_tr_' + name, 'fn_sys_' + name
        require(first[wrapper] < first[handler] and counts[wrapper] == counts[handler] > 1,
                f'missing Linux {name} dispatch')
    for name in ('mkdir', 'unlink', 'rename', 'rmdir', 'utimensat', 'statx', 'ftruncate'):
        wrapper = 'fn_tr_' + {'utimensat': 'touch_now', 'statx': 'stat_at'}.get(name, name)
        handler = 'fn_sys_' + name
        require(first[wrapper] < first[handler] and counts[wrapper] == counts[handler],
                f'bad Linux {name} dispatch')
    require(all(first[a] < first[b] for a, b in zip(chain, chain[1:])),
            'incorrect boot and native command sequence')
    require(counts['fn_sys_getpid'] >= 3 and counts['fn_ksh_parse'] >= 6
            and counts['fn_ku_app'] >= 4 and counts['syscall_return'] >= 12,
            'missing PID query, command parsing or completed syscalls')
    uname = ['fn_tr_uname', 'fn_sys_newuname']
    info = ['fn_tr_sysinfo', 'fn_sys_sysinfo']
    cpu = ['fn_tr_hwprobe', 'fn_k3_sys_hwprobe']
    # Every successful command must collect fresh data. Help and invalid
    # options return before entering the Linux query path.
    expected = ([['fn_kfetch_run', *uname, *info, *cpu]] * 6 + [['fn_kfetch_run']] * 2
                + [['fn_ku_uname', *uname]] * 3 + [['fn_ku_uptime', *info]] * 2
                + [['fn_ku_free', *info]] * 4
                + [['fn_ku_uname'], ['fn_ku_uptime'], ['fn_ku_free']])
    require(reports == expected, f'incorrect Linux query trace: {reports!r}')
    return dict(user_asid=asid, first_fetch=first, visits=dict(counts))


DURATION = rb'(?:\d+d )?(?:\d+h )?(?:\d+m )?\d+s'
LOAD = rb'\d+\.\d\d'


def check_kfetch(result, uart, plain, full=False, term=b'linux'):
    require(b'zero has two sides' not in result, 'unexpected kfetch slogan')
    if plain:
        require(b'\x1b' not in result and b'##' not in result, 'decorated plain report')
    else:
        require(result.count(b'\x1b[1;33m') == (19 if full else 12)
                and result.endswith(b'\x1b[45m  \x1b[0m\n')
                and b'\x1b[90m' in result and b'\x1b[37mO' in result
                and b'\x1b[33m' in result, 'missing Tux colors or terminal reset')
        rows = re.sub(rb'\x1b\[[0-9;]*m', b'', result).splitlines(True)
        require(len(rows) == (20 if full else 13) and rows[2].startswith(b'       ##O#O##')
                and rows[9].startswith(b'#' * 21) and rows[11].startswith(b'  ' + b'#' * 17),
                'bad Linux logo')
        result = b''.join(line[24:] for line in rows[:-1])
    release = uart.split(b' ', 3)[2]
    cpus = re.search(rb'^SLUB: .*CPUs=(\d+), Nodes=', uart, re.M)
    require(cpus and int(cpus[1]) > 0, 'missing Linux CPU count')
    pattern = (rb'OS +Trinitas\nKernel +Linux ' + re.escape(release)
               + rb'\nMachine +k3\nCPU +K-Three Balanced Ternary \(' + cpus[1]
               + rb' online\)\nABI +T27 \(8 registers, 27 trits each\)\nShell +ksh \(PID 1\)\n'
                 rb'Terminal +' + re.escape(term) + rb'\nUptime +' + DURATION
               + rb'\nTasks +[1-9]\d*\nLoad +'
               + b'  '.join([LOAD] * 3) + rb'\nMemory +(\d+) / (\d+) cells  '
               + (b'' if plain else rb'\[([#-]{10})\]  ')
               + rb'(\d+)%\nSwap +disabled\n')
    if full:
        pattern += (rb'Hostname +(?P<node>[^\n]+)\nBuild +(?P<build>[^\n]+)\n'
                    rb'Page +729 cells\nTimer +[1-9]\d* Hz, [1-9]\d* instructions per tick\n'
                    rb'Free +(?P<free>\d+) cells\n'
                    rb'Shared +\d+ cells\nBuffers +\d+ cells\n')
    fields = re.fullmatch(pattern, result)
    require(fields, f'bad kfetch output: {result!r}')
    used, total = int(fields[1]), int(fields[2])
    installed = int(re.search(rb'K3 RAM: (\d+) T27 cells', uart)[1])
    require(0 < used <= total <= installed and total % 729 == 0,
            'invalid sysinfo memory counts or unit')
    percent = used * 100 // total
    require(int(fields[3 if plain else 4]) == percent, 'wrong utilization percentage')
    if not plain:
        require(fields[3] == b'#' * (percent // 10) + b'-' * (10 - percent // 10),
                'incorrect memory bar')
    if full:
        require(used + int(fields['free']) == total, 'inconsistent kfetch free count')
        return total, fields['node'], fields['build']


def check_system(run, uart, details):
    total, node, version = details
    release = uart.split(b' ', 3)[2]
    require(run(b'uname\r') == b'Linux\n', 'uname system name')
    require(run(b'uname -mr -s\r') == b'Linux ' + release + b' k3\n', 'uname field order')
    require(run(b'uname -a\r') == b' '.join((b'Linux', node, release, version, b'k3\n')),
            'uname differs from kfetch or boot banner')
    require(re.fullmatch(rb'up ' + DURATION + rb', load average: ' +
                         b', '.join([LOAD] * 3) + rb'\n', run(b'uptime\r')), 'bad uptime')
    require(re.fullmatch(rb'up ' + DURATION + rb'\n', run(b'uptime -p\r')), 'bad uptime -p')
    for option, label, scale in [(b'', b'Cells', 1), (b' -k', b'Kcells', 1024),
                                 (b' -m', b'Mcells', 1024 * 1024)]:
        output = run(b'free' + option + b'\r')
        rows = [row.split() for row in output.splitlines()]
        require(len(rows) == 3 and rows[0] == [label, b'total', b'used', b'free', b'shared',
                                              b'buffers'] and rows[1][0] == b'Mem:'
                and rows[2] == [b'Swap:', b'0', b'0', b'0'], f'bad free table: {output!r}')
        size, used, available, shared, buffers = map(int, rows[1][1:])
        require(size == total // scale and 0 <= size - used - available <= int(scale > 1)
                and 0 <= shared <= size and 0 <= buffers <= size, 'bad free accounting')
    compact = run(b'free -h\r').splitlines()
    require(compact[1].split()[1] == f'{total * 10 // 1048576 / 10:.1f}Mc'.encode(),
            'bad free -h conversion')
    for command in (b'uname', b'uptime', b'free'):
        require(run(command + b' -z\r').startswith(b'usage: ' + command)
                and run(b'echo $?\r') == b'2\n', 'invalid option handling')


def check_directories(run):
    require(run(b'pwd\r') == b'/\n', 'initial cwd')
    root = run(b'ls -p /\r').splitlines()
    require(b'etc/' in root and b'init' in root and b'./' not in root,
            f'bad root directory listing: {root!r}')
    require(not run(b'cd /etc\r'), 'cd /etc')
    require(run(b'pwd\r') == b'/etc\n' and run(b'echo $PWD $OLDPWD\r') == b'/etc /\n',
            'physical cwd and environment disagree')
    listing = run(b'ls -a\r').splitlines()
    require({b'.', b'..', b'os-release', b'passwd', b'group'} <= set(listing)
            and len(listing) == len(set(listing)), f'bad directory entries: {listing!r}')
    require(run(b'ls -A\r').splitlines() == [p for p in listing if p not in (b'.', b'..')],
            'ls -A filtering')
    require(run(b'ls\r').splitlines() == [p for p in listing if not p.startswith(b'.')],
            'ls default filtering')
    require(run(b'cat os-release\r').startswith(b'NAME="Trinitas"\n'), 'relative open')
    require(run(b'ls passwd\r') == b'passwd\n', 'regular file operand')
    require(run(b'cd passwd\r').startswith(b'cd: passwd: not a directory')
            and run(b'echo $?\r') == b'1\n' and run(b'pwd\r') == b'/etc\n',
            'failed chdir modified cwd or status')
    require(run(b'ls missing-entry\r').startswith(b'ls: missing-entry: no such file')
            and run(b'echo $?\r') == b'1\n', 'missing path status')
    require(not run(b'cd ..\r') and run(b'pwd\r') == b'/\n', 'relative cd')
    require(run(b'cd -\r') == b'/etc\n' and run(b'pwd -P\r') == b'/etc\n', 'cd -')
    require(not run(b'cd\r') and run(b'pwd\r') == b'/\n', 'cd HOME')
    for command in (b'ls -z', b'cd / /etc', b'pwd -z'):
        require(run(command + b'\r').startswith(b'usage: ') and run(b'echo $?\r') == b'2\n',
                'directory command argument validation')


def check_files(run, token):
    work = b'/tmp/t27-' + token
    original = run(b'cat /etc/os-release\r')
    small = run(b'cat /etc/group\r')
    require(original.startswith(b'NAME="Trinitas"') and 0 < len(small) < len(original),
            'missing file copy fixtures')

    def ok(line):
        response = run(line + b'\r')
        require(not response and run(b'echo $?\r') == b'0\n',
                f'{line!r} failed: {response!r}')

    ok(b'mkdir ' + work)
    ok(b'cd ' + work)
    ok(b'touch blank')
    ok(b'cp /etc/os-release copy')
    require(run(b'cat copy\r') == original, 'copy data changed')
    previous = run(b'ls -l copy\r').split()
    ok(b'touch copy')
    require(run(b'cat copy\r') == original, 'touch truncated existing file')
    listing = run(b'ls -l\r')
    for size, filename in [(0, b'blank'), (len(original), b'copy')]:
        row = (rb'^-rw[-x][r-][w-][-x][r-][w-][-x] 1 0 0 +' + str(size).encode()
               + rb' \d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{9} ' + filename + rb'$')
        require(re.search(row, listing, re.M), f'invalid ls -l metadata: {listing!r}')
    current = next(line.split() for line in listing.splitlines() if line.endswith(b' copy'))
    require(previous[:5] == current[:5] and previous[5:7] < current[5:7],
            'touch failed to advance mtime or changed the file metadata')
    require(run(b'cp copy ./copy\r').startswith(b'cp: source and destination are the same')
            and run(b'echo $?\r') == b'1\n' and run(b'cat copy\r') == original,
            'copying a file onto itself lost data')
    ok(b'mkdir -p one/two')
    ok(b'mkdir -p one/two')
    require(run(b'ls -ld one/two\r').startswith(b'drwx'), 'directory mode')
    ok(b'mv copy one/two')
    require(b'directory not empty' in run(b'rm -d one/two\r')
            and run(b'echo $?\r') == b'1\n', 'rm removed a populated directory')
    require(run(b'cat one/two/copy\r') == original and b'copy' not in run(b'ls\r').splitlines(),
            'rename did not move the source')
    ok(b'cp /etc/group one/two/copy')
    require(run(b'cat one/two/copy\r') == small, 'overwrite left stale data')
    ok(b'rm blank one/two/copy')
    ok(b'rm -d one/two one')
    # The genuine T27X executable contains zero and non-octet cells and
    # requires many reads and writes. Compare length and executable mode.
    source = run(b'ls -l /init\r').split()
    ok(b'cp /init program')
    duplicate = run(b'ls -l program\r').split()
    require(source[0] == duplicate[0] == b'-rwxr-xr-x' and source[4] == duplicate[4]
            and int(source[4]) > 729, f'bad multi-page copy: {source!r} {duplicate!r}')
    ok(b'rm program')
    ok(b'touch -c absent')
    ok(b'rm -f absent')
    require(not run(b'ls\r'), 'temporary files remain')
    ok(b'cd /')
    ok(b'rm -d ' + work)


def interact(vm, master, log, timeout, check_stdin):
    deadline = time.monotonic() + timeout
    uart = bytearray()

    def receive():
        delay = deadline - time.monotonic()
        if delay <= 0 or not select.select([vm.stdout], [], [], delay)[0]:
            raise TimeoutError('timeout waiting for UART output')
        chunk = os.read(vm.stdout.fileno(), 8192)
        if not chunk:
            raise ValueError('VM exited before the next prompt')
        log.write(chunk)
        log.flush()
        uart.extend(chunk)
        if b'Kernel panic' in uart or b'unable to open an initial console' in uart:
            raise ValueError('kernel panic or missing initial console')

    def prompt():
        while not uart.endswith(PROMPT):
            receive()

    prompt()
    require(uart.startswith(b'Linux version 6.18.67 ') and
            b'Run /init as init process\n' in uart and
            b'Trinitas kinit (PID 1)\n' in uart, 'missing Linux /init handoff')
    require(b'WARNING: CPU:' not in uart and b'BUG:' not in uart,
            'kernel warning or BUG before PID 1 prompt, inspect guest.stdout')
    print('Linux reached the Trinitas prompt', flush=True)
    token = secrets.token_hex(12).encode()
    exchanges = [
        (b'pid\r', b'1\n'),
        (b'CHECK=' + token + b'\r', b''),
        (b'echo "T27-$CHECK"\n', b'T27-' + token + b'\n'),
        (b'false\r', b''),
        (b'echo $?\r', b'1\n'),
        (b'cat /etc/os-release\r', b'NAME="Trinitas"\nID=trinitas\n'),
        (b'grep -F root /etc/passwd\r', b'root:!:0:0:root:/:/bin/ksh\n'),
        (b'echo editX\x7fed\r', b'edited\n'),
    ]
    if check_stdin:
        exchanges.extend([
            (b'wc\r\na b\r\n\x04', b'1 2 4\n'),
            (b'cat\r\x03', b'^C\n'),
            (b'echo $?\r', b'130\n'),
        ])
    def run(command):
        start = len(uart)
        require(os.write(master, command) == len(command), 'short PTY write')
        receive()
        prompt()
        # The interactive shell echoes the command before emitting its result.
        _, newline, result = uart[start:-len(PROMPT)].partition(b'\n')
        require(newline, f'missing command echo for {command!r}')
        return bytes(result)

    for command, expected in exchanges:
        result = run(command)
        require(result.startswith(expected) if expected else not result,
                f'unexpected output for {command!r}: {result!r}')
    commands = run(b'help\r').split()
    require(all(name in commands for name in b'kfetch uptime uname free ls cd pwd mkdir touch rm cp mv'.split()),
            'missing console commands in help')
    check_directories(run)
    check_files(run, token)
    check_kfetch(run(b'kfetch\r'), uart, False)
    check_kfetch(run(b'kfetch --plain\r'), uart, True)
    details = check_kfetch(run(b'kfetch --full --plain\r'), uart, True, full=True)
    require(check_kfetch(run(b'kfetch --full\r'), uart, False, full=True) == details,
            'full reports disagree on total memory or UTS fields')
    require(not run(b'TERM=dumb\r'), 'failed to set TERM')
    check_kfetch(run(b'kfetch\r'), uart, True, term=b'dumb')
    require(not run(b'TERM=linux\r'), 'failed to restore TERM')
    require(not run(b'NO_COLOR=1\r'), 'failed to set NO_COLOR')
    check_kfetch(run(b'kfetch\r'), uart, True)
    require(run(b'echo $?\r') == b'0\n', 'kfetch exit status')
    usage = run(b'kfetch --help\r')
    require(usage.startswith(b'usage: kfetch ') and run(b'echo $?\r') == b'0\n',
            'kfetch help')
    require(run(b'kfetch --unknown\r') == usage and run(b'echo $?\r') == b'2\n',
            'kfetch invalid option')
    check_system(run, uart, details)
    # Ctrl-] ends K3VM's terminal session. Linux and PID 1 remain running.
    os.write(master, b'\x1d')
    vm.wait(timeout=10)
    trailer = vm.stdout.read()
    log.write(trailer)
    status = re.fullmatch(rb'status=running steps=(\d+) pc=(\d+)\n', trailer)
    require(vm.returncode == 130 and status, 'expected a live guest stopped by Ctrl-]')
    return bytes(uart), token.decode(), int(status[1])


def check_vmlinux(args, names):
    """Tie the traced K3B and kernel PCs to the actual Kbuild output."""
    system_map = args.vmlinux.with_name('System.map')
    addresses = {}
    with system_map.open() as stream:
        for line in stream:
            address, kind, name = line.split()
            if kind.isupper() and name in KERNEL:
                require(name not in addresses, 'ambiguous System.map symbol ' + name)
                addresses[name] = int(address, 16)
    for name in KERNEL:
        require(addresses.get(name) == names[name], 'System.map disagreement for ' + name)
    with tempfile.TemporaryDirectory(dir=args.output) as tmp:
        image = Path(tmp) / 'check.k3b'
        symbols = Path(tmp) / 'check.map.json'
        subprocess.run([sys.executable, ROOT/'tools/k3vmlinux.py', args.vmlinux,
                        '-o', image, '--map', symbols], check=True, timeout=90)
        require(filecmp.cmp(image, args.image, shallow=False), 'K3B differs from vmlinux')
        require(json.loads(symbols.read_bytes()) == json.loads(args.map.read_bytes()),
                'trace map differs from vmlinux')
    return [('vmlinux', args.vmlinux), ('system_map', system_map)]


def capture(args):
    names = watch_points(json.loads(args.map.read_bytes()), json.loads(args.init_map.read_bytes()))
    command = [str(ROOT / 'build/k3vm'), '--control', '--uart-terminal',
               '--memory-limit', str(args.memory_limit), '-s', str(args.steps)]
    for pc in names.values():
        command += ['--trace-pc', str(pc)]
    command.append(str(args.image))
    dest = args.output
    dest.mkdir(parents=True)
    inputs = [('image', args.image), ('map', args.map), ('init_map', args.init_map)]
    if args.vmlinux:
        inputs.extend(check_vmlinux(args, names))
    hashes = {}
    for key, path in inputs:
        with path.open('rb') as stream:
            hashes[key + '_sha256'] = hashlib.file_digest(stream, 'sha256').hexdigest()
    (dest / 'command.json').write_text(json.dumps(command, indent=2) + '\n')
    trace = dest / 'instructions.log'
    master, slave = pty.openpty()
    saved = termios.tcgetattr(slave)
    try:
        # Make the input PTY controlling, so its VINTR actually reaches K3VM.
        # A separate stdout pipe keeps host terminal CRLF out of the UART log.
        with trace.open('wb') as err, (dest / 'guest.stdout').open('wb') as log:
            with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE, stderr=err,
                                  start_new_session=True,
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    uart, token, executed = interact(vm, master, log, args.timeout,
                                                       args.check_stdin)
                finally:
                    if vm.poll() is None:
                        vm.kill()
        require(termios.tcgetattr(slave) == saved, 'terminal settings were not restored')
    finally:
        os.close(master)
        os.close(slave)
    (dest / 'uart.bin').write_bytes(uart)
    summary = verify_trace(trace, names, executed)
    summary['ram'] = ram_accounting(uart, args.memory_limit)
    summary.update(instructions=executed, vm_exit=vm.returncode, challenge=token,
                   trace_pcs=names, checked_stdin=args.check_stdin, uart_octets=len(uart))
    for key, path in inputs:
        with path.open('rb') as stream:
            require(hashlib.file_digest(stream, 'sha256').hexdigest() == hashes[key + '_sha256'],
                    'boot input changed during capture: ' + str(path))
    summary.update(hashes)
    (dest / 'execution.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(f"PASS: live PID 1 in ASID {summary['user_asid']}, "
          f"{summary['visits']['syscall_return']} syscall returns, {executed} instructions")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, required=True)
    parser.add_argument('--map', type=Path, required=True)
    parser.add_argument('--vmlinux', type=Path, help='check the Kbuild ELF and adjacent System.map')
    parser.add_argument('--init-map', type=Path, default=ROOT / 'trinitas/build/linux/init.map.json')
    parser.add_argument('--output', type=Path, required=True, help='new evidence directory')
    parser.add_argument('--check-stdin', action='store_true',
                        help='also test CRLF, Ctrl-D and Ctrl-C in native stream commands')
    parser.add_argument('--steps', type=int, default=4000000000)
    parser.add_argument('--timeout', type=int, default=600, help='overall wall-clock seconds')
    parser.add_argument('--memory-limit', type=int, default=128 * 1024 * 1024)
    capture(parser.parse_args())


if __name__ == '__main__':
    try:
        main()
    except (OSError, KeyError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(f'Trinitas boot: {exc}')
