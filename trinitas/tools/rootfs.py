# SPDX-License-Identifier: EUPL-1.2
"""Reproducible configuration rootfs and explicit external newc octet encoder.

No host executables or VM test harnesses are installed as native Linux programs.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import stat
import sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'


def newc_entry(name, data, mode, inode, epoch):
    # All masks, hex fields and four-octet padding belong to the Linux newc
    # external binary format, never to native T27 memory or pointer layout.
    encoded_name = name.encode('ascii') + b'\0'
    fields = [inode, mode, 0, 0, 2 if stat.S_ISDIR(mode) else 1, epoch,
              len(data), 0, 0, 0, 0, len(encoded_name), 0]
    if any(not 0 <= value <= 0xffffffff for value in fields):
        raise ValueError('newc external u32 field overflow')
    header = b'070701' + ''.join(f'{value:08x}' for value in fields).encode('ascii')
    result = header + encoded_name
    result += b'\0' * (-len(result) % 4)
    result += data
    result += b'\0' * (-len(data) % 4)
    return result


def create(epoch=0):
    if epoch < 0 or epoch > 0xffffffff:
        raise ValueError('epoch outside external newc u32 range')
    BUILD.mkdir(exist_ok=True)
    output = BUILD / 'rootfs'
    staging = BUILD / 'rootfs.staging'
    if staging.exists():
        shutil.rmtree(staging)
    staging.mkdir()
    for name in ['bin', 'sbin', 'etc', 'etc/kinit/services', 'etc/kinit/targets',
                 'proc', 'sys', 'dev', 'run', 'tmp', 'root', 'usr/bin', 'var/log']:
        (staging / name).mkdir(parents=True, exist_ok=True)
    source = ROOT / 'rootfs'
    for item in sorted(source.rglob('*')):
        if item.is_symlink():
            raise ValueError('rootfs source symlinks are not accepted')
        relative = item.relative_to(source)
        if item.is_dir():
            (staging / relative).mkdir(parents=True, exist_ok=True)
        elif item.is_file():
            (staging / relative).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(item, staging / relative)
    for kind in ['services', 'targets']:
        for item in sorted((ROOT / 'kinit' / kind).iterdir()):
            if item.is_file():
                text = item.read_text()
                if item.name == 'console.service':
                    text = text.replace('Exec=/bin/kbox sh', 'Exec=/bin/ksh')
                (staging / 'etc' / 'kinit' / kind / item.name).write_text(text)
    files = []
    archive = bytearray()
    for inode, item in enumerate(sorted(staging.rglob('*')), start=1):
        name = item.relative_to(staging).as_posix()
        if item.is_dir():
            permission = 0o1777 if name == 'tmp' else 0o700 if name == 'root' else 0o755
            item.chmod(permission)
            data, mode = b'', stat.S_IFDIR + permission
        else:
            data = item.read_bytes()
            # Text templates are explicit UTF-8 external files. No assumption
            # that their octet storage is native char-cell storage is made.
            data.decode('utf-8')
            item.chmod(0o644)
            mode = stat.S_IFREG + 0o644
            files.append({'path': name, 'sha256': hashlib.sha256(data).hexdigest(), 'octets': len(data)})
        archive += newc_entry(name, data, mode, inode, epoch)
    archive += newc_entry('TRAILER!!!', b'', 0, len(files) + 100, epoch)
    archive += b'\0' * (-len(archive) % 512)
    for item in sorted(staging.rglob('*'), reverse=True):
        os.utime(item, (epoch, epoch))
    staging.chmod(0o755)
    os.utime(staging, (epoch, epoch))
    if output.exists():
        shutil.rmtree(output)
    staging.rename(output)
    (BUILD / 'initramfs.cpio').write_bytes(archive)
    manifest = {'format': 'trinitas-rootfs-v1', 'architecture': 'native-T27',
                'bootable': False, 'native_executables': [], 'epoch': epoch,
                'reason': 'Native Linux executable/startup/syscall ABI not yet verified; configuration-only image',
                'archive_sha256': hashlib.sha256(archive).hexdigest(), 'files': files}
    (BUILD / 'rootfs-manifest.json').write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n')
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--epoch', type=int, default=0)
    parser.add_argument('--require-bootable', action='store_true')
    args = parser.parse_args()
    if args.require_bootable:
        parser.error('native Linux executable/startup/syscall ABI unavailable; no bootable image can be produced')
    try:
        manifest = create(args.epoch)
    except (OSError, ValueError) as error:
        print('rootfs:', error, file=sys.stderr)
        return 1
    print('Created configuration-only rootfs and initramfs.cpio; bootable=false')
    print('archive sha256:', manifest['archive_sha256'])
    return 0


if __name__ == '__main__':
    sys.exit(main())
