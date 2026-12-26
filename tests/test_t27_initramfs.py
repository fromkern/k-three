#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise the native T27X and T27R packer independently of a boot."""
from pathlib import Path
import runpy
import stat
import unittest

ROOT = Path(__file__).resolve().parents[1]
packer = runpy.run_path(ROOT/'linux/scripts/make-t27-initramfs.py')
encode = packer['executable']
PAGE = 729
LIMIT = (3**27 - 1) // 2


class Initramfs(unittest.TestCase):
    def setUp(self):
        self.image = dict(base=3**16, entry=3**16 + 1, text_cells=PAGE,
                          cells=[-LIMIT, LIMIT] + [0] * (PAGE - 2) + [-32, 0, 0])

    def test_signed_cells_and_bss(self):
        payload = encode(self.image)
        self.assertEqual(payload[:10], [84, 50, 55, 88, 1, 3**16, 3**16 + 1,
                                        PAGE, PAGE + 1, PAGE + 3])
        self.assertEqual(payload[10:] + [0, 0], self.image['cells'])

    def test_negative_pointer(self):
        base = 3**27 - 3**14
        self.assertEqual(encode(dict(self.image, base=base, entry=base + 2))[5:7],
                         [-3**14, 2 - 3**14])

    def test_reject_layout(self):
        for fields in [dict(base=0), dict(base=3**16 + 1), dict(text_cells=1),
                       dict(entry=3**16 + PAGE), dict(text_cells=PAGE * 2),
                       dict(cells=[LIMIT + 1] * PAGE), dict(cells=[False] * PAGE),
                       dict(cells=[0] * (3**12 + 1))]:
            with self.subTest(fields=fields.keys()), self.assertRaises(ValueError):
                encode(dict(self.image, **fields))

    def test_archive(self):
        payload = encode(self.image)
        mode = stat.S_IFREG + 0o755
        archive, files = packer['pack']([('/init', mode, payload)])
        self.assertEqual(archive[:8], [84, 50, 55, 82, 1, 6, mode, len(payload)])
        self.assertEqual(archive[8:14], list(b'/init\0'))
        self.assertEqual(archive[14:], payload)
        self.assertEqual(files, [dict(path='/init', mode=mode, size_cells=len(payload))])


if __name__ == '__main__':
    unittest.main()
