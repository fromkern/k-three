# SPDX-License-Identifier: EUPL-1.2
"""Build separate T27X console and command images outside the Trinitas tree."""
import json
from pathlib import Path
import importlib.util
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
                    '-I../linux/arch/k3/include/uapi', '-o', assembly], cwd=TR, check=True)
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
    # Use the same source list and storage alignment as the single-task
    # console. Only the Linux console's applet call goes through k3_launch.
    profile = tr_tool('build_linux', build_dir)
    tr_tool('rootfs', build_dir).create(0)
    objects = {}
    for name in profile.SOURCES:
        if name == 'ksh/src/console.c':
            obj = compile_user(TR/name, build_dir/'console.k3o', '-Dku_app=k3_launch')
        else:
            obj = profile.compile_source(name)
        objects[name] = obj
    storage = objects.pop(profile.STORAGE)
    launch = compile_user(ROOT/'linux/user/launch.c', build_dir/'launch.k3o')
    base = profile.BASE
    cells, entry, symbols = link([*objects.values(), launch, storage], base, 'start')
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
    return init, kbox
