# SPDX-License-Identifier: EUPL-1.2
"""Build separate T27X console and command images outside the Trinitas tree."""
import json
from pathlib import Path
import importlib.util
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
TR = ROOT / 'trinitas'
sys.path.insert(0, str(ROOT / 'tools'))
from k3ld import link, read_object, PAGE_CELLS


def compile_user(source, output, *defines, align=False):
    output.parent.mkdir(exist_ok=True, parents=True)
    assembly = output.with_suffix('.s')
    subprocess.run([sys.executable, ROOT/'tools/k3native.py', source,
                    '--library', '--link-symbols', '-DTRINITAS_LINUX=1', *defines,
                    '-Iklibc/include', '-Ikinit/include', '-Iksh/include',
                    '-Ikutils/include', '-Ikfetch/include',
                    '-I../linux/arch/k3/include/uapi', '-I../linux/user',
                    '-o', assembly], cwd=TR, check=True)
    if align:
        assembly.write_text(f'.align {PAGE_CELLS}\n' + assembly.read_text())
    subprocess.run([ROOT/'build/k3asm', '-r', assembly, '-o', output], check=True)
    return read_object(output)


def tr_tool(name, output):
    spec = importlib.util.spec_from_file_location(name, TR/'tools'/(name+'.py'))
    module = importlib.util.module_from_spec(spec)
    previous = sys.dont_write_bytecode
    try:
        sys.dont_write_bytecode = True
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = previous
    module.BUILD = output
    return module


def build(work):
    build_dir = work/'user'
    profile = tr_tool('build_linux', build_dir)
    tr_tool('rootfs', build_dir).create(0)
    # The Linux console has its own process model. Apply its integration
    # changes to private inputs, leaving the standalone ksh build intact.
    shell = build_dir / 'shell'
    shell.mkdir(exist_ok=True)
    for name in ('console.c', 'parser.c', 'storage.c'):
        shutil.copyfile(TR/'ksh/src'/name, shell/name)
    subprocess.run(['git', 'apply', '--whitespace=error', ROOT/'linux/user/ksh-jobs.patch'],
                   cwd=shell, check=True, env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(build_dir)))
    objects = {}
    for name in profile.SOURCES:
        if name in ('ksh/src/console.c', 'ksh/src/parser.c', profile.STORAGE):
            defines = ['-Dku_app=k3_launch'] if name == 'ksh/src/console.c' else []
            obj = compile_user(shell/Path(name).name, shell/Path(name).with_suffix('.k3o').name,
                               *defines, align=name == profile.STORAGE)
        else:
            obj = profile.compile_source(name)
        objects[name] = obj
    storage = objects.pop(profile.STORAGE)
    launch = compile_user(ROOT/'linux/user/launch.c', build_dir/'launch.k3o')
    jobs = compile_user(ROOT/'linux/user/jobs.c', build_dir/'jobs.k3o')
    redirect = compile_user(ROOT/'linux/user/redirect.c', build_dir/'redirect.k3o')
    base = profile.BASE
    cells, entry, symbols = link([*objects.values(), launch, jobs, redirect, storage], base, 'start')
    text = symbols['exports']['g_shell_env'] - base
    if text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable console segment')
    init = dict(base=base, entry=entry, text_cells=text, cells=cells)
    (work/'out/init.map.json').write_text(json.dumps(symbols, indent=2)+'\n')

    # Keep the command's I/O workspace in its own writable segment.
    inputs = [objects[name] for name in ('klibc/src/start.s', 'klibc/src/io.c',
              'klibc/src/string.c', 'klibc/src/linux.c', 'kutils/src/app.c',
              'kutils/src/text.c', 'kutils/src/system.c')]
    inputs.append(compile_user(ROOT/'linux/user/kbox.c', build_dir/'kbox.k3o'))
    inputs.append(compile_user(ROOT/'linux/user/kbox_storage.c', build_dir/'data.k3o', align=True))
    cells, entry, symbols = link(inputs, base, 'start')
    text = symbols['exports']['g_kbox_workspace'] - base
    if text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable command segment')
    kbox = dict(base=base, entry=entry, text_cells=text, cells=cells)
    (work/'out/kbox.map.json').write_text(json.dumps(symbols, indent=2)+'\n')

    # KWM runs as its own T27X process with a private RW segment.
    inputs = [objects[name] for name in ('klibc/src/start.s', 'klibc/src/io.c',
              'klibc/src/string.c', 'klibc/src/linux.c')]
    for unit in ('kwm_main', 'kwm_shell', 'kwm', 'kwm_storage'):
        inputs.append(compile_user(ROOT/'linux/user'/(unit+'.c'), build_dir/(unit+'.k3o'),
                                   align=unit == 'kwm_storage'))
    cells, entry, symbols = link(inputs, base, 'start')
    text = symbols['exports']['g_desk'] - base
    if text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable KWM segment')
    kwm = dict(base=base, entry=entry, text_cells=text, cells=cells)
    (work/'out/kwm.map.json').write_text(json.dumps(symbols, indent=2)+'\n')
    return init, kbox, kwm
