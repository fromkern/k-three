# SPDX-License-Identifier: EUPL-1.2
"""Host-only functional checks; all mutable paths are private temporary fixtures."""
from pathlib import Path
import os
import platform
import subprocess
import sys
import tempfile


def main():
    utility = str(Path(sys.argv[1]).resolve())
    fetch = str(Path(sys.argv[2]).resolve()) if len(sys.argv) > 2 else None
    with tempfile.TemporaryDirectory(prefix='trinitas-utils-') as temporary:
        directory = Path(temporary)
        def run(command, *arguments, data=None, status=0):
            result = subprocess.run([utility, command, *map(str, arguments)], cwd=directory,
                                    input=data, text=True, stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, timeout=10)
            assert result.returncode == status, (command, result.returncode, result.stderr)
            return result.stdout
        assert run('echo', 'zero', 'has', 'two', 'sides') == 'zero has two sides\n'
        assert run('echo', '-n', 'a', 'b') == 'a b'
        assert run('pwd').strip() == str(directory)
        run('true'); run('false', status=1)
        run('mkdir', 'sub'); assert (directory / 'sub').is_dir()
        run('touch', 'a'); assert (directory / 'a').is_file()
        (directory / 'a').write_text('one two\nthree\nfour')
        assert run('cat', 'a') == 'one two\nthree\nfour'
        assert run('cat', data='stdin\n') == 'stdin\n'
        assert run('head', '-n', '1', 'a') == 'one two\n'
        assert run('head', '-n', '0', 'a') == ''
        assert run('tail', '-n', '1', 'a') == 'four'
        assert run('grep', 'three', 'a') == 'three\n'
        run('grep', 'absent', 'a', status=1)
        run('grep', 'x', 'absent', status=2)
        assert run('wc', 'a').split()[:3] == ['2', '4', '18']
        assert 'a' in run('ls').splitlines()
        run('cp', 'a', 'b'); assert (directory / 'b').read_bytes() == (directory / 'a').read_bytes()
        run('cp', 'a', 'a', status=1); assert (directory / 'a').read_text() == 'one two\nthree\nfour'
        run('mv', 'b', 'c'); assert not (directory / 'b').exists() and (directory / 'c').exists()
        run('rm', 'c'); assert not (directory / 'c').exists()
        run('rm', 'missing', status=1); run('rm', '-f', 'missing')
        assert run('uname').strip() == platform.system()
        assert platform.release() in run('uname', '-a')
        assert 'PATH=' in run('env')
        assert run('clear') == '\x1b[2J\x1b[H'
        run('sleep', '0'); run('sleep', '-1', status=2)
        run('head', '-n', '3812798742494', 'a', status=2)
        run('does-not-exist', status=2)
        if fetch:
            result = subprocess.run([fetch], text=True, capture_output=True, timeout=10)
            assert result.returncode == 0, result.stderr
            assert platform.release() in result.stdout and platform.machine() in result.stdout
            assert 'host reference' in result.stdout
    print('host kutils: all 19 commands and real kfetch checks passed')


if __name__ == '__main__':
    main()
