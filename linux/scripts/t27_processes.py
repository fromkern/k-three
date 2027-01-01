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
    # These units include large zero-fill network or document buffers.
    if source.name in ('storage.c', 'kbox_storage.c', 'kwm_storage.c'):
        defines = (*defines, '--sections')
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


def build(work, services=False):
    build_dir = work/'user'
    profile = tr_tool('build_linux', build_dir)
    tr_tool('rootfs', build_dir).create(0)
    shutil.copytree(ROOT/'linux/user/web', build_dir/'rootfs/web')
    # The Linux console has its own process model. Apply its integration
    # changes to private inputs, leaving the standalone ksh build intact.
    shell = build_dir / 'shell'
    shell.mkdir(exist_ok=True)
    for name in ('console.c', 'parser.c', 'storage.c'):
        shutil.copyfile(TR/'ksh/src'/name, shell/name)
    subprocess.run(['git', 'apply', '--whitespace=error', ROOT/'linux/user/ksh-jobs.patch'],
                   cwd=shell, check=True, env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(build_dir)))
    mode = ['-DK3_SERVICES=1'] if services else []
    objects = {}
    for name in profile.SOURCES:
        if name in ('ksh/src/console.c', 'ksh/src/parser.c', profile.STORAGE):
            defines = ['-Dku_app=k3_launch'] if name == 'ksh/src/console.c' else []
            obj = compile_user(shell/Path(name).name, shell/Path(name).with_suffix('.k3o').name,
                               *defines, *mode, align=name == profile.STORAGE)
        elif services and name == 'kinit/src/linux.c':
            obj = compile_user(TR/name, build_dir/'session.k3o', *mode)
        else:
            obj = profile.compile_source(name)
        objects[name] = obj
    if services:
        objects['kctl'] = compile_user(TR/'kctl/src/linux.c', build_dir/'kctl.k3o', *mode)
    objects['tls13'] = compile_user(ROOT/'linux/user/tls13.c', build_dir/'tls13.k3o')
    objects['wget'] = compile_user(ROOT/'linux/user/wget.c', build_dir/'wget.k3o')
    objects['dns'] = compile_user(ROOT/'linux/user/dns.c', build_dir/'dns.k3o')
    objects['ping'] = compile_user(ROOT/'linux/user/ping.c', build_dir/'ping.k3o')
    storage = objects.pop(profile.STORAGE)
    launch = compile_user(ROOT/'linux/user/launch.c', build_dir/'launch.k3o', *mode)
    jobs = compile_user(ROOT/'linux/user/jobs.c', build_dir/'jobs.k3o', *mode)
    redirect = compile_user(ROOT/'linux/user/redirect.c', build_dir/'redirect.k3o')
    base = profile.BASE
    cells, entry, symbols = link([*objects.values(), launch, jobs, redirect, storage], base, 'start')
    text = symbols['exports']['g_shell_env'] - base
    if text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable console segment')
    init = dict(base=base, entry=entry, text_cells=text, cells=cells)
    console_map = 'ksh.map.json' if services else 'init.map.json'
    (work/'out'/console_map).write_text(json.dumps(symbols, indent=2)+'\n')

    # Keep the command's I/O workspace in its own writable segment.
    inputs = [objects[name] for name in ('klibc/src/start.s', 'klibc/src/io.c',
              'klibc/src/string.c', 'klibc/src/linux.c', 'kutils/src/app.c',
              'kutils/src/text.c', 'kutils/src/system.c')]
    # Reuse ksh's actual filesystem applets and give the standalone kfetch
    # process its own identity without changing the console's built-in.
    # kbox receives argv from execve. Pull in the directory reader and
    # diagnostics without the console's cd, pwd, environment and parser.
    # The console above still links the complete original directory unit.
    shutil.copyfile(TR/'ksh/src/directory.c', shell/'directory.c')
    subprocess.run(['git', 'apply', '--whitespace=error', ROOT/'linux/user/kbox-listing.patch'],
                   cwd=shell, check=True, env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(build_dir)))
    inputs.append(compile_user(shell/'directory.c', shell/'directory.k3o', '-DKBOX_LISTING_ONLY=1'))
    inputs.extend(objects[name] for name in ('klibc/src/stat.c', 'ksh/src/files.c', 'ksh/src/listing.c'))
    shutil.copyfile(TR/'kfetch/src/linux.c', shell/'kfetch.c')
    subprocess.run(['git', 'apply', '--whitespace=error', ROOT/'linux/user/kfetch-applet.patch'],
                   cwd=shell, check=True, env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(build_dir)))
    fetch = compile_user(shell/'kfetch.c', shell/'kfetch.k3o')
    inputs.append(fetch)
    inputs.extend([objects['ping'], objects['dns'], objects['tls13'], objects['wget']])
    inputs.append(compile_user(ROOT/'linux/user/kbox.c', build_dir/'kbox.k3o', *mode))
    if services:
        inputs.append(compile_user(TR/'kinit/linux/kstatd.c', build_dir/'kstatd.k3o'))
    inputs.append(compile_user(ROOT/'linux/user/kbox_storage.c', build_dir/'data.k3o', align=True))
    cells, entry, symbols = link(inputs, base, 'start')
    text = symbols['exports']['g_kbox_workspace'] - base
    if text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable command segment')
    kbox = dict(base=base, entry=entry, text_cells=text, cells=cells)
    (work/'out/kbox.map.json').write_text(json.dumps(symbols, indent=2)+'\n')

    # KWM runs as its own T27X process with a private RW segment.
    inputs = [objects[name] for name in ('klibc/src/start.s', 'klibc/src/io.c',
              'klibc/src/string.c', 'klibc/src/linux.c', 'klibc/src/stat.c')]
    inputs.extend([objects['kutils/src/system.c'], fetch])
    for unit in ('kwm_main', 'kwm_shell', 'kwm_info', 'kwm_files', 'kwm_calc',
                 'kweb_html', 'kweb', 'kwm_tree', 'kwm_i3', 'tde', 'tde_art',
                 'kwm_draw', 'kwm', 'kwm_storage'):
        inputs.append(compile_user(ROOT/'linux/user'/(unit+'.c'), build_dir/(unit+'.k3o'),
                                   align=unit == 'kwm_storage'))
    cells, entry, symbols = link(inputs, base, 'start')
    text = symbols['exports']['g_desk'] - base
    if text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable KWM segment')
    kwm = dict(base=base, entry=entry, text_cells=text, cells=cells)
    (work/'out/kwm.map.json').write_text(json.dumps(symbols, indent=2)+'\n')
    return init, kbox, kwm


def supervisor(work):
    base = tr_tool('build_linux', work/'user').BASE
    inputs = [read_object(work/'user/klibc/src'/(name+'.k3o'))
              for name in ('start', 'io', 'string', 'linux', 'stat')]
    for name in ('src/config', 'src/dependency', 'src/lifecycle', 'src/logging',
                 'linux/unit_file', 'linux/units', 'linux/process', 'linux/control',
                 'linux/admin', 'linux/monitor', 'linux/reexec', 'linux/preferences',
                 'linux/storage'):
        # Only the final, zero-filled arrays need the large .bss layout.
        # Keep executable code and literals before the T27X RX/RW split.
        options = ['--sections'] if name == 'linux/storage' else []
        inputs.append(compile_user(TR/'kinit'/(name+'.c'), work/'user/kinit'/(name+'.k3o'),
                                   *options, align=name == 'linux/storage'))
    cells, entry, symbols = link(inputs, base, 'start')
    text = symbols['exports']['g_manager'] - base
    if entry != base or text % PAGE_CELLS or text != symbols['modules'][-1]['base'] - base or any(cells[text:]):
        raise ValueError('invalid writable manager segment')
    (work/'out/init.map.json').write_text(json.dumps(symbols, indent=2)+'\n')
    return dict(base=base, entry=entry, text_cells=text, cells=cells)


def install_units(work):
    root = work/'user/rootfs'
    config = root/'etc/kinit'
    for path in (TR/'kinit/linux/units').iterdir():
        folder = 'targets' if path.suffix == '.target' else 'services'
        shutil.copyfile(path, config/folder/path.name)
    paths = sorted([*config.glob('services/*.service'), *config.glob('targets/*.target')])
    (config/'units').write_text(''.join('/' + path.relative_to(root).as_posix() + '\n'
                                        for path in paths))
