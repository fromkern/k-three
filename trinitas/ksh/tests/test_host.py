# SPDX-License-Identifier: EUPL-1.2
"""Real host process tests. Not native Linux userspace evidence."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

binary = str(Path(sys.argv[1]).resolve()) if len(sys.argv) > 1 else str(Path('build/host/ksh').resolve())

def run(script, status=0, output=None, cwd=None):
    result = subprocess.run([binary, '-c', script], cwd=cwd, capture_output=True, text=True, timeout=10)
    assert result.returncode == status, (script, result.returncode, result.stdout, result.stderr)
    if output is not None:
        assert result.stdout == output, (script, result.stdout, output)
    return result

run('export VALUE="two words"; /bin/echo "$VALUE"; unset VALUE; /bin/echo "${VALUE}gone"', output='two words\ngone\n')
run('VALUE=assigned; export VALUE; /bin/echo "$VALUE"', output='assigned\n')
run('/bin/echo abc | /usr/bin/wc -c', output='4\n')
run('false; /bin/echo $?; true; /bin/echo $?', output='1\n0\n')
run('no-such-trinitas-command', status=127)
run('/a/path/that/does/not/exist', status=127)
run('echo bad |', status=2)
run('echo "unfinished', status=2)
run('exit 7; /bin/echo unreachable', status=7, output='')
run('exit invalid', status=2)
run('/bin/echo one # ignored ; /bin/echo not-run\n/bin/echo two', output='one\ntwo\n')
run('/bin/echo "*"', output='*\n')
with tempfile.TemporaryDirectory(prefix='ksh-') as directory:
    run('/bin/echo one > file; /bin/echo two >> file; /bin/cat < file', output='one\ntwo\n', cwd=directory)
    run('export VALUE=test > builtin; /bin/echo restored', output='restored\n', cwd=directory)
    assert Path(directory, 'builtin').read_text() == ''
    run('/bin/cat missing 2> errors; /bin/cat errors > copied', cwd=directory)
    assert 'missing' in Path(directory, 'errors').read_text()
    assert Path(directory, 'copied').read_text() == Path(directory, 'errors').read_text()
    run('pwd; cd /; pwd', output=directory+'\n/\n', cwd=directory)
    script = Path(directory, 'script')
    script.write_text('export VALUE=script\n/bin/echo "$VALUE"\n')
    result = subprocess.run([binary, str(script)], capture_output=True, text=True, timeout=10)
    assert result.returncode == 0 and result.stdout == 'script\n'
    script.write_bytes(b'echo x\0echo y')
    result = subprocess.run([binary, str(script)], capture_output=True, text=True, timeout=10)
    assert result.returncode == 2
    for _ in range(15):
        run('true | false | true; true > out; true < out', cwd=directory)
print('host ksh execution: environment, real exec/pipe/redirection, scripts, status, errors and descriptor reuse passed')
