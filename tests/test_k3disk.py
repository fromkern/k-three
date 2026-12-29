# SPDX-License-Identifier: EUPL-1.2
import sys
import tempfile
import unittest
from pathlib import Path

from t27fs_media import legacy_disk, pressure_disk, sector, record

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import k3disk as disk


class DiskTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / 'test.k3d'
        self.content = bytes(range(135))
        legacy_disk(self.path, self.content)
        self.image = self.path.read_bytes()
        self.payload = disk.unpack(self.image)

    def test_transport(self):
        self.assertEqual(len(self.payload), 256 * 432)
        other = self.path.with_name('full')
        pressure_disk(other)
        self.assertEqual(len(disk.unpack(other.read_bytes())), 6561 * 432)
        for bad in (b'', self.image[:-1], self.image + b'x',
                    self.image[:3] + b'\x02' + self.image[4:],
                    self.image[:12] + b'\xff' + self.image[13:]):
            with self.assertRaises(disk.DiskError):
                disk.unpack(bad)

    def test_ownership(self):
        import fcntl
        with self.path.open('rb') as owner:
            fcntl.flock(owner, fcntl.LOCK_EX)
            with self.assertRaisesRegex(disk.DiskError, 'busy'):
                disk.snapshot(self.path)
        self.assertEqual(disk.snapshot(self.path), self.image)
        alias = self.path.with_name('alias')
        alias.symlink_to(self.path)
        with self.assertRaises(OSError):
            disk.snapshot(alias)

    def test_trits(self):
        edge = (3**27 - 1) // 2
        cells = [edge, -edge, 0, -1, 1, 3**26, -729, 65536]
        self.assertEqual(list(disk.decode(sector(cells)[:54])), cells)
        for data in (b'x', bytes(26) + b'\xc0'):
            with self.assertRaises(disk.DiskError):
                list(disk.decode(data))

    def test_rechecksummed_invalid_media(self):
        import zlib
        data = bytearray(self.image)
        data[12 + 200 * 432] = 12
        data[8:12] = zlib.crc32(data[12:]).to_bytes(4, 'little')
        with self.assertRaisesRegex(disk.DiskError, 'sector 200'):
            disk.unpack(data)

    def changed(self, index, data):
        import zlib
        image = bytearray(self.image)
        start = 12 + index * 432
        image[start:start + 432] = data
        image[8:12] = zlib.crc32(image[12:]).to_bytes(4, 'little')
        return bytes(image)

    def test_superblock(self):
        self.assertEqual(disk.Volume(self.image).first, 32)
        for header in (sector([]), sector([*b'T27FS', 1, 256, 64, 28])):
            with self.assertRaises(disk.DiskError):
                disk.Volume(self.changed(0, header))

    def test_catalog(self):
        self.assertEqual(disk.Volume(self.image).entries[1].size, 135)
        for bad in (record('..'), record('a/b'), record('x', -1),
                    sector([0, 33188, 0, 0] + [65] * 60), sector([1])):
            with self.assertRaises(disk.DiskError):
                disk.Volume(self.changed(2, bad))

    def test_parents(self):
        self.assertIn('/data/legacy/saved', disk.Volume(self.image).paths)
        for bad in (record('legacy'), record('file', parent=1), record('lost', parent=4),
                    record('loop', parent=2, mode=16877)):
            with self.assertRaises(disk.DiskError):
                disk.Volume(self.changed(2, bad))

    def test_chain(self):
        v = disk.Volume(self.image)
        self.assertEqual(v.paths['/data/legacy/saved'].chain, (255, 32, 99))
        for slot, length, head in [(1, 64, 255), (1, 200, 255), (1, 3, 31), (2, 7, 99)]:
            with self.assertRaises(disk.DiskError):
                disk.Volume(self.changed(slot, record('x', length, head)))

    def test_unlinked(self):
        v = disk.Volume(self.changed(1, sector([])))
        self.assertEqual(v.orphans, [32, 99, 255])
        self.assertFalse(v.owners)

    def test_check(self):
        import subprocess
        import json
        args = [sys.executable, disk.__file__, str(self.path), 'check']
        self.assertEqual(json.loads(subprocess.check_output(args))['used'], 3)
        self.assertEqual(self.path.read_bytes(), self.image)
        self.path.write_bytes(b'invalid')
        bad = subprocess.run(args, capture_output=True)
        self.assertEqual(bad.returncode, 1)
        self.assertIn(b'K3D', bad.stderr)

    def test_space(self):
        info = disk.info(disk.Volume(self.image))
        self.assertEqual(info['free_slots'], 25)
        self.assertEqual(info['free_cells'], 221 * 64)
        self.assertEqual(info['file_cells'], 135)

    def test_ls(self):
        v = disk.Volume(self.image)
        self.assertEqual(disk.ls(v, '.'), ['legacy'])
        self.assertEqual(disk.ls(v, '/data/legacy/'), ['saved'])
        with self.assertRaises(disk.DiskError):
            disk.ls(v, 'legacy/saved')

    def test_metadata(self):
        m = disk.metadata(disk.Volume(self.image), './legacy/saved')
        self.assertEqual((m['mode'], m['allocated_cells']), ('-rw-r--r--', 192))

    def test_tree(self):
        rows = disk.tree(disk.Volume(self.image))
        self.assertEqual([x['path'] for x in rows], ['/data/legacy', '/data/legacy/saved'])
        self.assertEqual(rows[0]['mode'], 'drwxr-xr-x')

    def test_subtree(self):
        v = disk.Volume(self.changed(2, record('legacy2')))
        self.assertEqual(disk.du(v, '.')['records'], 3)
        self.assertEqual(disk.du(v, 'legacy')['records'], 2)
        self.assertEqual(disk.du(v, 'legacy')['slack_cells'], 57)

    def test_range(self):
        v = disk.Volume(self.image)
        self.assertEqual(disk.words(v, 'legacy/saved', '62', '71'), list(range(62, 133)))
        self.assertEqual(disk.words(v, 'legacy/saved', 135, 0), [])
        for args in [(-1, 0), (135, 1), (1, -1), ('x', 2)]:
            with self.assertRaises(disk.DiskError):
                disk.words(v, 'legacy/saved', *args)

    def test_text(self):
        self.assertEqual(disk.text(disk.Volume(self.image), 'legacy/saved'),
                         self.content.decode('latin1'))
        with self.assertRaises(disk.DiskError):
            disk.text(disk.Volume(self.changed(32, sector([-1]))), 'legacy/saved')

    def test_extents(self):
        legacy = disk.extents(disk.Volume(self.image), 'legacy/saved')
        self.assertEqual([r['start'] for r in legacy], [255, 32, 99])
        other = self.path.with_name('pressure')
        pressure_disk(other)
        self.assertEqual(disk.extents(disk.Volume(other.read_bytes()), 'ballast'),
                         [dict(start=347, count=5989)])

    def test_owner(self):
        v = disk.Volume(self.image)
        self.assertEqual([disk.owner(v, i) for i in (0, 2, 28, 33, 255)],
                         ['superblock', 'catalog', 'allocation map', 'free', '/data/legacy/saved'])
        with self.assertRaises(disk.DiskError):
            disk.owner(v, '256')

    def test_fragmentation(self):
        self.assertEqual(disk.fragmentation(disk.Volume(self.image)),
                         dict(free_runs=2, largest_free_run=155, split_files=['/data/legacy/saved']))

    def test_executable(self):
        import t27fs_media as media
        blocks = [bytes(432)] * 256
        blocks[1] = record('app', 739, 32, mode=0o100755)
        base = 2 * 3**26
        blocks[32] = sector([*b'T27X', 1, base - 3**27, base + 7 - 3**27, 729, 729, 900])
        path = self.path.with_name('app')
        links = [0] * 32 + list(range(33, 44)) + [0] + [-1] * 212
        media.write_image(path, 1, 27, blocks, links)
        header = disk.t27x(disk.Volume(path.read_bytes()), 'app')
        self.assertEqual(header['entry'], base + 7)
        self.assertTrue(header['execute_bits'])
        with self.assertRaises(disk.DiskError):
            disk.t27x(disk.Volume(self.image), 'legacy/saved')

    def test_digest_ignores_padding(self):
        expected = disk.digest(disk.Volume(self.image), 'legacy/saved')
        v = disk.Volume(self.changed(99, sector([*self.content[128:], 123])))
        self.assertEqual(disk.digest(v, 'legacy/saved'), expected)
        v = disk.Volume(self.changed(99, sector([*self.content[128:-1], -123])))
        self.assertNotEqual(disk.digest(v, 'legacy/saved'), expected)

    def test_diff(self):
        v = disk.Volume(self.image)
        other = self.path.with_name('other')
        other.write_bytes(self.changed(32, sector([])))
        self.assertEqual(disk.diff(v, other)['changed'], ['/data/legacy/saved'])
        other.write_bytes(self.changed(1, record('empty')))
        self.assertEqual(disk.diff(v, other), dict(added=['/data/empty'],
                         removed=['/data/legacy/saved'], changed=[]))

    def test_backup(self):
        v = disk.Volume(self.image)
        dest = self.path.with_name('copy')
        disk.backup(v, str(dest))
        self.assertEqual(dest.read_bytes(), self.image)
        self.assertFalse(dest.stat().st_mode & 0o077)
        with self.assertRaises(FileExistsError):
            disk.backup(v, str(dest))

    def test_extract(self):
        dest = self.path.with_name('out')
        bad = disk.Volume(self.changed(32, sector([256])))
        with self.assertRaises(disk.DiskError):
            disk.extract(bad, 'legacy/saved', str(dest))
        self.assertFalse(dest.exists())
        disk.extract(disk.Volume(self.image), 'legacy/saved', str(dest))
        self.assertEqual(dest.read_bytes(), self.content)

    def test_dump(self):
        data = disk.dump(disk.Volume(self.image), '99')
        self.assertEqual(data['owner'], '/data/legacy/saved')
        self.assertEqual(data['cells'], list(range(128, 135)) + [0] * 57)
        with self.assertRaises(disk.DiskError):
            disk.dump(disk.Volume(self.image), '-1')

    def test_migrated_volume(self):
        import t27fs_media as media
        blocks = [bytes(432)] * 6561
        blocks[27] = record('legacy', mode=16877)
        blocks[1] = record('saved', len(self.content), 570, 27)
        links = [0] * 347 + [-1] * 6214
        links[570], links[347], links[414] = 347, 414, 0
        for i, block in enumerate([570, 347, 414]):
            blocks[block] = sector(self.content[64*i:64*(i+1)])
        other = self.path.with_name('upgraded')
        media.write_image(other, 2, 243, blocks, links)
        media.check_v2(other.read_bytes(), self.content)
        self.assertEqual(disk.diff(disk.Volume(self.image), other),
                         dict(added=[], removed=[], changed=[]))

    def test_sync_failure(self):
        from unittest.mock import patch
        dest = self.path.with_name('out')
        with patch('os.fsync', side_effect=OSError('failed sync')):
            with self.assertRaisesRegex(OSError, 'failed sync'):
                disk.backup(disk.Volume(self.image), str(dest))
        self.assertEqual(list(dest.parent.iterdir()), [self.path])


if __name__ == '__main__':
    unittest.main()
