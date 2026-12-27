# SPDX-License-Identifier: EUPL-1.2
"""Guest commands and trace checks for the full Kbuild job-control profile."""
from collections import Counter
import re
import secrets
from test_trinitas_boot import require

JOB_CALLS = ('fn_sys_kill', 'fn_sys_setpgid', 'fn_sys_ioctl', 'fn_get_signal', 'fn_sys_sched_yield',
             'fn_sys_pause', 'fn_kill_pgrp', 'fn_sys_clock_nanosleep')


def job_commands(run):
    def wait_for(label, expected):
        # No wall-clock sleeps. While the signal is in flight the shell
        # can still see a running process on the guest CPU.
        for _ in range(8):
            state = run(b'jobs')
            if state == expected:
                return
            require(state == label, 'incorrect job state: ' + repr(state))
        raise ValueError('no job transition to ' + repr(expected))

    token = secrets.token_hex(5).encode()
    require(not run(b'jobs'), 'initial job table')
    require(run(b"echo 'a&b|c'") == b'a&b|c\n', 'quoted metacharacters')
    require(b'empty pipeline' in run(b'echo nope | &'), 'accepted a missing stage')
    require(run(b'echo ' + token + b'|grep ' + token + b'|cat') == token + b'\n',
            'three-stage pipeline')
    require(not run(b'echo ok | grep absent') and run(b'echo $?') == b'1\n',
            'last pipeline status')
    running = run(b'pause&')
    match = re.fullmatch(rb'\[1\] Running (\d+) pause\n', running)
    require(match and int(match[1]) > 1, 'background launch: ' + repr(running))
    pid = match[1]
    require(run(b'echo $!') == pid + b'\n' and run(b'jobs') == running, 'PID or running job')
    stopped = running.replace(b'Running', b'Stopped')
    require(not run(b'kill -STOP %1') and run(b'jobs') == stopped, 'stop by job ID')
    require(run(b'bg %1') == running and run(b'jobs') == running, 'resume in background')
    require(run(b'fg %1', b'\x1a') == stopped, 'Ctrl-Z on foreground group')
    require(run(b'echo $?') == b'147\n', 'stop status')
    require(not run(b'fg', b'\x03') and run(b'echo $?') == b'130\n', 'foreground SIGINT')
    require(not run(b'jobs'), 'foreground child not reaped')
    launched = run(b'pause | cat &')
    require(re.fullmatch(rb'\[2\] Running \d+ pause \| cat\n', launched), 'background pipeline')
    require(not run(b'kill -STOP %2') and b'Stopped' in run(b'jobs'), 'pipeline stop')
    require(run(b'bg') == launched, 'pipeline continue')
    require(not run(b'kill %2'), 'terminate group')
    wait_for(launched, launched.replace(b'Running', b'Done'))
    require(not run(b'jobs'), 'reaped pipeline retained after Done')
    require(b'no such job' in run(b'fg %2'), 'stale job accepted')
    sleeper = run(b'sleep 30 &')
    require(re.fullmatch(rb'\[3\] Running \d+ sleep 30\n', sleeper), 'background sleep')
    require(not run(b'sleep 0') and run(b'echo $?') == b'0\n', 'nanosleep failed')
    require(not run(b'kill -9 $!'), 'numeric PID kill failed')
    wait_for(sleeper, sleeper.replace(b'Running', b'Done'))
    require(not run(b'jobs'), 'reaped sleeper retained')
    reader = run(b'cat &')
    require(re.fullmatch(rb'\[4\] Running \d+ cat\n', reader), 'background reader')
    wait_for(reader, reader.replace(b'Running', b'Stopped'))
    require(run(b'fg %4', token + b'\x04') == token, 'foreground input was lost')
    require(not run(b'jobs'), 'reader not reaped')
    # Send the stop key together with the launch line. A blocking read
    # of the close-on-exec pipe could deadlock if the stop precedes exec.
    require(re.fullmatch(rb'\[5\] Stopped \d+ run cat\n', run(b'run cat', b'\x1a')),
            'stopped external command did not return control')
    require(run(b'fg %5', token + b'\x04') == token and not run(b'jobs'),
            'external command did not resume and return input')
    return dict(pid=int(pid), token=token.decode())


def verify_jobs(path, names, entry, returned):
    by_pc = {pc: name for name, pc in names.items()}
    counts = Counter()
    asids = set()
    previous = 0
    with path.open() as stream:
        for line in stream:
            fields = dict(piece.split('=', 1) for piece in line.split())
            step, pc, asid = (int(fields[key]) for key in ('fetched', 'pc', 'after_asid'))
            require(step > previous, 'non-monotonic job trace')
            previous = step
            if pc in (entry, returned):
                require(fields['after_mode'] == 'user' and asid, 'invalid user ASID')
                asids.add(asid)
                continue
            require(fields['after_mode'] == 'kernel' and not asid, 'bad kernel ASID')
            counts[by_pc[pc]] += 1
    for name in ('start', 'fn_start_kernel', *JOB_CALLS, 'fn_anon_pipe_read', 'fn_anon_pipe_write'):
        require(counts[name], 'unexecuted function ' + name)
    # Two foreground pipes, pause, a background pipe, two sleeps, cat and run cat.
    stages = 3 + 2 + 1 + 2 + 2 + 1 + 1
    for call in ('fn_sys_fork', 'fn_k3_copy_image', 'fn_do_exit', 'fn_release_task'):
        require(counts[call] == stages, 'unexpected child count at ' + call)
    require(counts['fn_sys_execve'] == 1 and len(asids) == stages + 2 and
            counts['fn_sys_dup3'] == 8 and counts['fn_sys_setpgid'] == stages * 2,
            'pipeline descriptors, private ASIDs or process groups')
    require(counts['fn_sys_clock_nanosleep'] >= 2 and counts['fn_kill_pgrp'] >= 4,
            'missing guest sleep or console group signal')
    return dict(counts=counts, asids=sorted(asids))
