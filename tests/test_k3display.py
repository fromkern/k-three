#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""The display boundary can be tested without a desktop session or Tk."""
import itertools
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import k3display as lcd


class DisplayBoundary(unittest.TestCase):
    def test_default_scale(self):
        self.assertEqual(lcd.default_scale(640, 480), 1)
        self.assertEqual(lcd.default_scale(800, 600), 2)
        self.assertEqual(lcd.default_scale(1366, 768), 3)
        self.assertEqual(lcd.default_scale(3840, 2160), 3)

    def test_scanout(self):
        ramp = bytes(range(27))
        raw = lcd.ppm(ramp * (lcd.FRAME // 27))
        prefix = b'P6\n324 216\n255\n'
        self.assertTrue(raw.startswith(prefix))
        expected = b''.join(bytes(p) for p in itertools.product([0, 128, 255], repeat=3))
        self.assertEqual(raw[len(prefix):], expected * (lcd.FRAME // 27))

    def test_bad_frames(self):
        for pixels in (bytes(lcd.FRAME-1), bytes(lcd.FRAME+1), bytes([27]) * lcd.FRAME):
            with self.assertRaises(ValueError):
                lcd.ppm(pixels)

    def test_keys(self):
        for sym, char, code in [('F2', 'Return', b'\r'), ('F3', 'Tab', b'\t'),
                                ('F4', 'f', b'f'), ('F5', 'r', b'r'), ('F6', 'q', b'q')]:
            self.assertEqual(lcd.keysym(sym, '', False), b'\x1b' + code)
            self.assertEqual(lcd.keysym(char, char if len(char) == 1 else '', True),
                             b'\x1b' + code)
        self.assertEqual(lcd.keysym('q', 'q', False), b'q')
        self.assertEqual(lcd.keysym('BackSpace', '', False), b'\x7f')

    def test_wide(self):
        frame = bytes([26]) * (486 * 324)
        self.assertEqual(lcd.ppm(frame, lcd.WIDE), b'P6\n486 324\n255\n' + b'\xff' * (3*len(frame)))
        self.assertEqual(lcd.button(971, 647, 2, True, lcd.WIDE), b'\x1bR485323')
        self.assertEqual(lcd.default_scale(1366, 768, lcd.WIDE), 2)
        with self.assertRaises(ValueError):
            lcd.ppm(frame)
        for key, seq in [('Up', '[A'), ('Next', '[6~'), ('Escape', '\x1b'),
                         ('F8', '3'), ('F11', 'z'), ('Delete', '[3~')]:
            self.assertEqual(lcd.keysym(key, '', False), b'\x1b' + seq.encode())

    def test_pointer(self):
        self.assertEqual(lcd.button(-1, -12, 3, False), b'\x1bM000000')
        self.assertEqual(lcd.button(305, 307, 3, False), b'\x1bM101102')
        self.assertEqual(lcd.button(2000, 3000, 3, True), b'\x1bR323215')


if __name__ == '__main__':
    unittest.main()
