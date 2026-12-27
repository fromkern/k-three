# SPDX-License-Identifier: EUPL-1.2
"""Challenge native redirection through the guest UART, then check Linux PCs."""
from collections import Counter
import re
import secrets
from test_trinitas_boot import require

REDIRECT_CALLS = ('fn_sys_dup', 'fn_sys_open', 'fn_sys_close', 'fn_sys_read', 'fn_sys_write',
                  'fn_do_truncate', 'fn_generic_write_checks_count', 'fn_sys_setpgid')


def redirect_commands(run):
    token = secrets.token_hex(5).encode()

    def quiet(cmd):
        output = run(cmd)
        require(not output, f'unexpected UART output for {cmd!r}: {output!r}')

    def content(path, expected):
        actual = run(b'cat <' + path)
        require(actual == expected, f'{path!r} contains {actual!r}, expected {expected!r}')

    quiet(b"F='file name'")
    quiet(b'echo stale-data >"$F"')
    quiet(b'echo a>"$F"')
    quiet(b'echo ' + token + b' >> "$F"')
    content(b'"$F"', b'a\n' + token + b'\n')
    quiet(b'echo old >first')
    quiet(b'echo "literal < > >> 2>" >first >second')
    content(b'first', b'')
    content(b'second', b'literal < > >> 2>\n')
    quiet(b'>second')
    content(b'second', b'')
    quiet(b'cd /etc > /unused')
    require(run(b'pwd') == b'/etc\n', 'redirect lost parent cd')
    quiet(b'cd /')
    quiet(b'cd /absent 2>err')
    require(run(b'echo $?') == b'1\n', 'builtin failure status')
    content(b'err', b'cd: /absent: no such file or directory\n')
    quiet(b'echo keep >dest')
    quiet(b'echo never 2>err <absent >dest')
    require(run(b'echo $?') == b'1\n', 'failed open must skip execution')
    content(b'err', b'ksh: absent: no such file or directory\n')
    content(b'dest', b'keep\n')
    require(run(b'echo never >dest <absent') == b'ksh: absent: no such file or directory\n',
            'error or descriptor restoration mismatch')
    content(b'dest', b'')
    require(b'missing redirection path' in run(b'echo bad > &') and
            run(b'echo $?') == b'2\n', 'accepted a missing operand')
    quiet(b'run /absent 2>err')
    require(run(b'echo $?') == b'127\n', 'missing exec status')
    content(b'err', b'run: execve -2\n')
    quiet(b'run cat <"$F" | grep ' + token + b' >out')
    content(b'out', token + b'\n')
    quiet(b'echo separate >dest | cat >empty')
    content(b'dest', b'separate\n')
    content(b'empty', b'')
    quiet(b'echo ignored | cat <dest >override')
    content(b'override', b'separate\n')
    pipeline = b'cat <"$F" | grep ' + token + b' >>out 2>err &'
    started = run(pipeline)
    require(re.fullmatch(rb'\[1\] Running \d+ .*\n', started), 'background pipeline launch')
    quiet(b'jobs >snapshot')
    state = run(b'cat snapshot')
    done = started.replace(b'Running', b'Done')
    for _ in range(8):
        if state == done:
            break
        require(state == started, 'bad background state: ' + repr(state))
        state = run(b'jobs')
    require(state == done and not run(b'jobs'), 'background pipeline was not collected')
    content(b'out', (token + b'\n') * 2)
    content(b'err', b'')
    require(run(b'echo ' + token) == token + b'\n', 'stdout not restored')
    require(run(b'cd /absent') == b'cd: /absent: no such file or directory\n', 'stderr not restored')
    return dict(token=token.decode())


def verify_redirects(path, names, entry, returned):
    by_pc = {pc: name for name, pc in names.items()}
    counts = Counter()
    asids = set()
    previous = 0
    with path.open() as stream:
        for line in stream:
            fields = dict(piece.split('=', 1) for piece in line.split())
            step, pc, asid = (int(fields[key]) for key in ('fetched', 'pc', 'after_asid'))
            require(step > previous, 'non-monotonic redirection trace')
            previous = step
            if pc in (entry, returned):
                require(fields['after_mode'] == 'user' and asid, 'invalid user ASID')
                asids.add(asid)
                continue
            require(fields['after_mode'] == 'kernel' and not asid, 'bad kernel ASID')
            counts[by_pc[pc]] += 1
    for name in ('start', 'fn_start_kernel', *REDIRECT_CALLS, 'fn_anon_pipe_read', 'fn_anon_pipe_write'):
        require(counts[name], 'unexecuted function ' + name)
    require(counts['fn_sys_dup3'] >= 2 * counts['fn_sys_dup'], 'missing descriptor restoration')
    stages = 1 + 4 * 2
    require(counts['fn_sys_fork'] == counts['fn_release_task'] == stages, 'lost pipeline child')
    require(counts['fn_sys_setpgid'] == 2 * stages and counts['fn_sys_execve'] == 2 and
            len(asids) == stages + 2, 'incorrect process groups or exec address spaces')
    return dict(counts=counts, asids=sorted(asids))
