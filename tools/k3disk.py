#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Offline, read-only inspection of K-THREE disks."""
import argparse
import fcntl
import json
import os
import stat
import sys
import tempfile
import zlib
from dataclasses import dataclass

CELLS = 64
SECTOR = 432
SECTORS = {1: 256, 2: 6561}


class DiskError(ValueError):
    """Malformed image or invalid request."""


# All four pairs in each octet must be valid, even outside live files.
INVALID = bytes(bool(b & (b >> 1) & 0x55) for b in range(256))


def unpack(image):
    if len(image) < 12 or image[:3] != b'K3D' or image[3] not in SECTORS:
        raise DiskError('unknown K3D header')
    count = SECTORS[image[3]]
    if (image[4:6] != bytes([27, CELLS]) or
            int.from_bytes(image[6:8], 'little') != count or len(image) != 12 + count * SECTOR):
        raise DiskError('invalid K3D geometry')
    payload = image[12:]
    if zlib.crc32(payload) != int.from_bytes(image[8:12], 'little'):
        raise DiskError('K3D checksum mismatch')
    invalid = payload.translate(INVALID).find(1)
    if invalid >= 0:
        raise DiskError(f'invalid trit in sector {invalid // SECTOR}')
    return payload


def snapshot(path):
    """Respect the exclusive lock held by K3VM across each generation."""
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    with os.fdopen(fd, 'rb') as src:
        try:
            fcntl.flock(fd, fcntl.LOCK_SH | fcntl.LOCK_NB)
        except BlockingIOError:
            raise DiskError('disk is busy, stop the VM first') from None
        st = os.fstat(fd)
        if not stat.S_ISREG(st.st_mode) or st.st_nlink != 1:
            raise DiskError('expected a regular, single-link disk')
        image = src.read(12 + max(SECTORS.values()) * SECTOR + 1)
        if not os.path.samestat(st, os.lstat(path)):
            raise DiskError('disk replaced during read')
        return image


def decode(data):
    """A group of four balanced words occupies exactly 27 octets."""
    if len(data) % 27:
        raise DiskError('incomplete packed group')
    for offset in range(0, len(data), 27):
        group = int.from_bytes(data[offset:offset + 27], 'little')
        for _ in range(4):
            value = 0
            for power in range(26, -1, -1):
                digit = (group >> (2 * power)) & 3
                if digit == 3:
                    raise DiskError('reserved trit encoding')
                value = 3 * value + (0, 1, -1)[digit]
            yield value
            group >>= 54


@dataclass
class Entry:
    parent: int
    mode: int
    size: int
    first: int
    name: str
    chain: tuple = ()


def entry(slot, raw, capacity):
    parent, mode, size, first, *name = raw
    if not mode:
        if parent or size or first or name[0]:
            raise DiskError(f'dirty empty record {slot}')
        return None
    if (not 0 < mode <= 65535 or not (stat.S_ISDIR(mode) or stat.S_ISREG(mode))
            or not 0 <= size <= capacity or (stat.S_ISDIR(mode) and size)):
        raise DiskError(f'invalid mode or size at slot {slot}')
    if 0 not in name:
        raise DiskError(f'unterminated name at slot {slot}')
    name = name[:name.index(0)]
    if not name or name in ([46], [46, 46]) or 47 in name:
        raise DiskError(f'invalid name at slot {slot}')
    # Use an unambiguous printable path even for non-octet guest cells.
    label = ''.join(chr(c) if 32 <= c < 127 and c != 37 else f'%{c};' for c in name)
    return Entry(parent, mode, size, first, label)


class Volume:
    def __init__(self, image):
        self.image = image
        self.payload = unpack(image)
        h = self.block(0)
        self.version = h[5]
        if self.version not in SECTORS:
            raise DiskError('missing or unsupported T27FS version')
        self.count = SECTORS[self.version]
        self.slots = {1: 27, 2: 243}[self.version]
        self.first = 1 + self.slots + (self.count + CELLS - 1) // CELLS
        if (h != [*b'T27FS', self.version, self.count, CELLS, self.slots] + [0] * 55
                or self.count > len(self.payload) // SECTOR
                or any(self.payload[self.count * SECTOR:])):
            raise DiskError('inconsistent T27FS superblock')

        self.entries = {}
        capacity = (self.count - self.first) * CELLS
        for slot in range(1, self.slots + 1):
            item = entry(slot, self.block(slot), capacity)
            if item:
                self.entries[slot] = item

        self.paths = {}
        for slot, item in self.entries.items():
            seen = {slot}
            parts = [item.name]
            parent = item.parent
            while parent:
                if parent in seen:
                    raise DiskError(f'parent cycle at slot {parent}')
                seen.add(parent)
                directory = self.entries.get(parent)
                if not directory or not stat.S_ISDIR(directory.mode):
                    raise DiskError(f'invalid parent of slot {slot}')
                parts.append(directory.name)
                parent = directory.parent
            path = '/data/' + '/'.join(reversed(parts))
            if path in self.paths:
                raise DiskError(f'duplicate path {path}')
            self.paths[path] = item

        links = []
        for index in range(1 + self.slots, self.first):
            links.extend(self.block(index))
        self.owners = {}
        for path, item in self.paths.items():
            block = item.first
            chain = []
            for _ in range(0, item.size, CELLS):
                if not self.first <= block < self.count:
                    raise DiskError(f'{path}: invalid data sector {block}')
                if block in self.owners:
                    raise DiskError(f'{path}: sector {block} already used by {self.owners[block]}')
                self.owners[block] = path
                chain.append(block)
                block = links[block]
            if block:
                raise DiskError(f'{path}: excess chain after {item.size} cells')
            item.chain = tuple(chain)

        # Linux reclaims unreachable sectors at mount, including open files
        # unlinked just before an unclean shutdown.
        self.orphans = [i for i in range(self.first, self.count)
                        if i not in self.owners and links[i] != -1]

    def block(self, index):
        if not 0 <= index < len(self.payload) // SECTOR:
            raise DiskError(f'invalid sector {index}')
        offset = index * SECTOR
        return list(decode(self.payload[offset:offset + SECTOR]))


COMMANDS = {}


def command(*arguments):
    def register(fn):
        COMMANDS[fn.__name__] = (fn, arguments)
        return fn
    return register


@command()
def check(v):
    """Validate the media and list sectors reclaimable at mount."""
    return dict(version=v.version, entries=len(v.entries), used=len(v.owners), orphans=v.orphans)


@command()
def info(v):
    """Report native geometry and free space after orphan reclamation."""
    blocks = v.count - v.first
    return dict(k3d=v.image[3], t27fs=v.version, sectors=v.count, sector_cells=CELLS,
                slots=v.slots, free_slots=v.slots - len(v.entries),
                capacity_cells=blocks * CELLS, free_cells=(blocks - len(v.owners)) * CELLS,
                file_cells=sum(item.size for item in v.entries.values()))


def resolve(v, path):
    path = path.rstrip('/')
    if path in ('', '.', '/data'):
        return '/data', None
    if not path.startswith('/'):
        path = '/data/' + path.removeprefix('./')
    if path not in v.paths:
        raise DiskError(f'no such guest path: {path}')
    return path, v.paths[path]


@command('path')
def ls(v, path):
    """List the names in a directory. Use . for the volume root."""
    root, item = resolve(v, path)
    if item and not stat.S_ISDIR(item.mode):
        raise DiskError(f'not a directory: {root}')
    return sorted(child.name for p, child in v.paths.items() if p.rsplit('/', 1)[0] == root)


@command('path')
def metadata(v, path):
    """Show the guest mode, logical size and allocated space."""
    name, item = resolve(v, path)
    if item is None:
        raise DiskError('the mount root has no disk record')
    return dict(path=name, mode=stat.filemode(item.mode), cells=item.size,
                allocated_cells=len(item.chain) * CELLS, first_sector=item.first)


@command()
def tree(v):
    """List all metadata in path order, independent of slot reuse."""
    return [metadata(v, path) for path in sorted(v.paths)]


@command('path')
def du(v, path):
    """Total the space occupied by a file or subtree."""
    name, _ = resolve(v, path)
    items = [item for p, item in v.paths.items() if p == name or p.startswith(name + '/')]
    used = sum(item.size for item in items)
    allocated = sum(len(item.chain) for item in items) * CELLS
    return dict(records=len(items), cells=used, allocated_cells=allocated,
                slack_cells=allocated - used)


def regular(v, path):
    name, item = resolve(v, path)
    if not item or not stat.S_ISREG(item.mode):
        raise DiskError(f'expected a regular file: {name}')
    return item


def number(value):
    try:
        return int(value)
    except ValueError:
        raise DiskError(f'expected an integer: {value}') from None


@command('path', 'offset', 'count')
def words(v, path, offset, count):
    """Read signed T27 cells from a zero-based file offset."""
    item = regular(v, path)
    start, size = number(offset), number(count)
    if start < 0 or size < 0 or start + size > item.size:
        raise DiskError('range outside file')
    result = []
    while size:
        page, skip = divmod(start, CELLS)
        n = min(CELLS - skip, size)
        result.extend(v.block(item.chain[page])[skip:skip + n])
        start += n
        size -= n
    return result


@command('path')
def text(v, path):
    """Read one character per cell as an escaped JSON string."""
    values = words(v, path, 0, regular(v, path).size)
    if any(c < 0 or c > 0x10ffff or 0xd800 <= c <= 0xdfff for c in values):
        raise DiskError('non-character data, use words')
    return ''.join(map(chr, values))


@command('path')
def extents(v, path):
    """Report ordered runs of adjacent physical sectors."""
    runs = []
    for block in regular(v, path).chain:
        if runs and runs[-1]['start'] + runs[-1]['count'] == block:
            runs[-1]['count'] += 1
        else:
            runs.append(dict(start=block, count=1))
    return runs


@command('sector')
def owner(v, sector):
    """Identify the owner or reserved role of a physical sector."""
    index = number(sector)
    if not 0 <= index < v.count:
        raise DiskError('sector outside volume')
    if not index:
        return 'superblock'
    if index <= v.slots:
        return 'catalog'
    if index < v.first:
        return 'allocation map'
    return v.owners.get(index, 'orphan' if index in v.orphans else 'free')


@command()
def fragmentation(v):
    """Measure contiguous free runs and files with split allocations."""
    longest = current = runs = 0
    for block in range(v.first, v.count):
        if block in v.owners:
            current = 0
        else:
            if not current:
                runs += 1
            current += 1
            longest = max(longest, current)
    split = [p for p, item in v.paths.items() if item.chain and len(extents(v, p)) > 1]
    return dict(free_runs=runs, largest_free_run=longest, split_files=sorted(split))


@command('path')
def t27x(v, path):
    """Check T27X layout and display the native load addresses."""
    item = regular(v, path)
    if item.size < 10:
        raise DiskError('truncated T27X header')
    header = words(v, path, 0, 10)
    if header[:5] != [*b'T27X', 1]:
        raise DiskError('unknown T27X header')
    base, entry_pc, code, stored, memory = [cell % (3**27) for cell in header[5:]]
    if (not 0 < base <= 3**27 - 1 - 3**13 or base % 729 or code % 729
            or not 0 < code <= stored <= memory <= 729 * 729
            or not base <= entry_pc < base + code or item.size != stored + 10):
        raise DiskError('invalid T27X layout')
    return dict(base=base, entry=entry_pc, text=code, stored=stored,
                memory=memory, execute_bits=bool(item.mode & 0o111))


@command('path')
def digest(v, path):
    """SHA-256 of the canonical ASCII signed cell stream, one per line."""
    import hashlib
    result = hashlib.sha256()
    left = regular(v, path).size
    for index in regular(v, path).chain:
        for value in v.block(index)[:left]:
            result.update(f'{value}\n'.encode('ascii'))
        left -= CELLS
    return result.hexdigest()


@command('other')
def diff(v, other):
    """Compare two offline disks by path, mode and native cell content."""
    target = Volume(snapshot(other))
    before, after = v.paths, target.paths
    changed = []
    for path in sorted(before.keys() & after.keys()):
        a, b = before[path], after[path]
        if (a.mode != b.mode or a.size != b.size or
                (a.size and digest(v, path) != digest(target, path))):
            changed.append(path)
    return dict(added=sorted(after.keys() - before.keys()),
                removed=sorted(before.keys() - after.keys()), changed=changed)


def save_new(destination, data):
    # Publish only complete, synced files. link() fails on an existing
    # destination, including a symlink created while we were writing.
    folder = os.path.dirname(destination) or '.'
    fd, tmp = tempfile.mkstemp(dir=folder, prefix='.k3disk-')
    try:
        with os.fdopen(fd, 'wb') as out:
            out.write(data)
            out.flush()
            os.fsync(fd)
        os.link(tmp, destination)
    finally:
        os.unlink(tmp)
    return dict(destination=destination, octets=len(data))


@command('destination')
def backup(v, destination):
    """Preserve a validated image exactly, without upgrading old media."""
    return save_new(destination, v.image)


@command('path', 'destination')
def extract(v, path, destination):
    """Save an octet-valued file under an explicit new host path."""
    values = words(v, path, 0, regular(v, path).size)
    if any(c < 0 or c > 255 for c in values):
        raise DiskError('file contains non-octet cells, use words')
    return save_new(destination, bytes(values))


@command('sector')
def dump(v, sector):
    """Read all 64 native cells from a physical sector, including slack."""
    return dict(owner=owner(v, sector), cells=v.block(number(sector)))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', help='offline K3D path')
    actions = parser.add_subparsers(dest='action', required=True)
    for name, (fn, arguments) in COMMANDS.items():
        sub = actions.add_parser(name, help=fn.__doc__)
        for key in arguments:
            sub.add_argument(key)
    args = parser.parse_args(argv)
    fn, arguments = COMMANDS[args.action]
    try:
        volume = Volume(snapshot(args.image))
        result = fn(volume, *(getattr(args, key) for key in arguments))
        print(json.dumps(result, indent=2, sort_keys=True))
    except (OSError, DiskError) as error:
        print(f'k3disk: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
