# SPDX-License-Identifier: EUPL-1.2
from pathlib import Path
import importlib.util
import stat
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('rootfs_builder', ROOT / 'tools/rootfs.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


def main():
    first = module.create()
    archive = (ROOT / 'build/initramfs.cpio').read_bytes()
    second = module.create()
    assert first == second and archive == (ROOT / 'build/initramfs.cpio').read_bytes()
    assert all(item.stat().st_mtime == 0 for item in (ROOT / 'build/rootfs').rglob('*'))
    assert not first['bootable'] and first['native_executables'] == []
    at, entries = 0, {}
    while True:
        assert archive[at:at+6] == b'070701'
        values = [int(archive[at+6+i*8:at+14+i*8], 16) for i in range(13)]
        assert values[2:4] == [0, 0] and values[5] == 0
        namesize, filesize = values[11], values[6]
        start = at + 110
        name = archive[start:start+namesize-1].decode('ascii')
        assert archive[start+namesize-1] == 0
        assert not name.startswith('/') and '..' not in name.split('/')
        start = (start + namesize + 3) // 4 * 4
        data = archive[start:start+filesize]
        at = (start + filesize + 3) // 4 * 4
        if name == 'TRAILER!!!':
            break
        assert name not in entries
        entries[name] = (values[1], data)
    assert entries['etc/passwd'][1].startswith(b'root:!:')
    assert stat.S_IMODE(entries['tmp'][0]) == 0o1777
    assert entries['etc/kinit/services/console.service'][1].find(b'Exec=/bin/ksh') >= 0
    assert not any(name in entries for name in ['init', 'sbin/kinit', 'bin/ksh'])
    rejected = subprocess.run([sys.executable, ROOT / 'tools/rootfs.py', '--require-bootable'],
                              capture_output=True)
    assert rejected.returncode != 0
    try:
        module.newc_entry('overflow', b'', 0, 0x100000000, 0)
        raise AssertionError('external u32 overflow accepted')
    except ValueError:
        pass
    print('host rootfs: deterministic archive, external framing, permissions, no host executables, boot refusal passed')


if __name__ == '__main__':
    main()
