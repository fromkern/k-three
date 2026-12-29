# SPDX-License-Identifier: EUPL-1.2
"""Independent packed K3D fixtures for native Linux mount and ENOSPC tests."""
import stat
import zlib

CELLS = 64
SECTOR_BYTES = 432


def packed_word(value):
    encoded = 0
    for shift in range(0, 54, 2):
        value, digit = divmod(value, 3)
        if digit == 2:
            value += 1
        encoded |= digit << shift
        if not value:
            return encoded
    raise ValueError('cell outside T27')


def sector(values):
    if len(values) > CELLS:
        raise ValueError('oversized sector')
    return sum(packed_word(v) << (54 * i) for i, v in enumerate(values)).to_bytes(
        SECTOR_BYTES, 'little')


def record(name, length=0, first=0, parent=0, mode=stat.S_IFREG + 0o644):
    return sector([parent, mode, length, first, *name.encode(), 0])


def write_image(path, version, slots, blocks, links):
    count = len(blocks)
    blocks[0] = sector([*b'T27FS', version, count, CELLS, slots])
    for offset in range(0, count, CELLS):
        blocks[slots + 1 + offset // CELLS] = sector(links[offset:offset + CELLS])
    payload = b''.join(blocks)
    with path.open('xb') as out:
        out.write(b'K3D' + bytes([version, 27, CELLS]) + count.to_bytes(2, 'little'))
        out.write(zlib.crc32(payload).to_bytes(4, 'little'))
        out.write(payload)


def pressure_disk(path):
    """Leave 224 free blocks and 27 free slots before the guest starts."""
    blocks = [bytes(SECTOR_BYTES)] * 6561
    first = 347
    last = len(blocks) - 1
    end = last - 224
    blocks[1] = record('ballast', (end - first) * CELLS, first)
    blocks[2] = record('tail', 5, last)
    blocks[last] = sector(b'last\n')
    for slot in range(3, 217):
        blocks[slot] = record(f'reserved{slot}')
    links = [0] * first + list(range(first + 1, end)) + [0] + [-1] * 224 + [0]
    write_image(path, 2, 243, blocks, links)


def legacy_disk(path, content):
    """A fragmented v1 file whose parent follows it in the catalog."""
    blocks = [bytes(SECTOR_BYTES)] * 256
    chain = [255, 32, 99]
    links = [0] * 32 + [-1] * 224
    blocks[1] = record('saved', len(content), chain[0], 27)
    blocks[27] = record('legacy', mode=stat.S_IFDIR + 0o755)
    for i, block in enumerate(chain):
        blocks[block] = sector(content[i * CELLS:(i + 1) * CELLS])
        links[block] = chain[i + 1] if i + 1 < len(chain) else 0
    write_image(path, 1, 27, blocks, links)


def check_v2(image, migrated=None):
    """Check the published generation, independent of in-memory inode state."""
    payload = image[12:]
    if (len(payload) != 6561 * SECTOR_BYTES or
            image[:8] != b'K3D' + bytes([2, 27, 64, 161, 25]) or
            int.from_bytes(image[8:12], 'little') != zlib.crc32(payload) or
            payload[:SECTOR_BYTES] != sector([*b'T27FS', 2, 6561, CELLS, 243])):
        raise AssertionError('invalid K3D or T27FS v2 generation')
    if migrated is None:
        return

    def block(index):
        return payload[index * SECTOR_BYTES:(index + 1) * SECTOR_BYTES]

    chain = [570, 347, 414]
    if block(1) != record('saved', len(migrated), chain[0], 27):
        raise AssertionError('incorrect v2 file metadata')
    for i, number in enumerate(chain):
        expected = sector(migrated[i * CELLS:(i + 1) * CELLS])
        page, offset = divmod(number, CELLS)
        bits = int.from_bytes(block(244 + page), 'little')
        link = (bits >> (offset * 54)) & ((1 << 54) - 1)
        following = chain[i + 1] if i + 1 < len(chain) else 0
        if block(number) != expected or link != packed_word(following):
            raise AssertionError(f'wrong migrated sector or link at {number}')
