#!/usr/bin/env python3
"""Preprocess native T27 port code, then compile with k3cc (no host C backend)."""
from pathlib import Path
import argparse
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('-o', '--output', required=True, type=Path)
    parser.add_argument('-I', dest='includes', action='append', default=[])
    parser.add_argument('-D', dest='defines', action='append', default=[])
    parser.add_argument('--library', action='store_true', help='omit implicit main/stack setup')
    parser.add_argument('--link-symbols', action='store_true', help='emit native object linkage declarations')
    parser.add_argument('--sections', action='store_true', help='emit native text, literals and zero-fill sections')
    parser.add_argument('--stack')
    parser.add_argument('--u32-runtime')
    parser.add_argument('--cpp', default=os.environ.get('K3CPP', 'cc'), help='host preprocessor executable')
    parser.add_argument('--compiler', default=os.environ.get('K3CC', str(ROOT / 'build/k3cc')))
    args = parser.parse_args()
    try:
        with tempfile.TemporaryDirectory(prefix='k3native-') as directory:
            scratch = Path(directory)
            preprocessed, assembly = scratch / 'unit.c', scratch / 'unit.s'
            command = [args.cpp, '-E', '-P', '-undef', '-nostdinc', '-x', 'c',
                       '-D__K3_NATIVE_T27__=1', '-D__K3_WORD_TRITS__=27', '-D__K3_WCHAR_TRITS__=27', '-I' + str(ROOT / 'linux/native/include')]
            command += ['-I' + path for path in args.includes]
            command += ['-D' + definition for definition in args.defines]
            command.append(str(args.source))
            with preprocessed.open('wb') as stream:
                result = subprocess.run(command, stdout=stream, check=False)
            if result.returncode:
                return result.returncode
            command = [args.compiler, str(preprocessed), '-o', str(assembly)]
            if args.library:
                command += ['--no-startup']
            if args.link_symbols:
                command += ['--link-symbols']
            if args.sections:
                command += ['--sections']
            if args.stack is not None:
                command += ['--stack', args.stack]
            if args.u32_runtime is not None:
                command += ['--u32-runtime', args.u32_runtime]
            result = subprocess.run(command, check=False)
            if result.returncode:
                return result.returncode
            if args.output.exists() and not args.output.is_file():
                raise ValueError('output must be a regular assembly file')
            with tempfile.NamedTemporaryFile(dir=args.output.parent, prefix='.k3native-', delete=False) as stream:
                temporary = Path(stream.name)
                try:
                    stream.write(assembly.read_bytes())
                    stream.flush()
                    os.fsync(stream.fileno())
                except BaseException:
                    temporary.unlink(missing_ok=True)
                    raise
            try:
                os.replace(temporary, args.output)
            finally:
                temporary.unlink(missing_ok=True)
    except (OSError, ValueError) as error:
        print('k3native: ' + str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
