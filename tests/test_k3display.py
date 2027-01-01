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

    def test_partial_upload(self):
        width, height = 7, 5
        base = bytearray(width * height)
        self.assertEqual(lcd.changed_rows(None, base, width), (0, height))
        self.assertEqual(lcd.changed_rows(bytes(base), base, width), (0, 0))
        for start in range(height):
            for end in range(start, height):
                frame = base.copy()
                frame[start*width] = 1
                frame[(end+1)*width-1] = 26
                top, bottom = lcd.changed_rows(base, frame, width)
                self.assertEqual((top, bottom), (start, end+1))
                band = frame[top*width:bottom*width]
                pixels = lcd.ppm(band, (width, bottom-top)).split(b'\n', 3)[3]
                self.assertEqual(pixels, b''.join(lcd.PALETTE[i] for i in band))
        for bad in (bytes(3), bytes(7), b''):
            with self.assertRaises(ValueError):
                lcd.changed_rows(base, bad, width)
        with self.assertRaises(ValueError):
            lcd.ppm(bytearray([0, 255, 0]), (3, 1))

    def test_keys(self):
        for sym, char, code in [('F2', 'Return', b'\r'), ('F3', 'Tab', b'\t'),
                                ('F4', 'f', b'f'), ('F5', 'r', b'r'), ('F6', 'q', b'q'),
                                ('F12', '6', b'6')]:
            self.assertEqual(lcd.keysym(sym, '', False), b'\x1b' + code)
            self.assertEqual(lcd.keysym(char, char if len(char) == 1 else '', True),
                             b'\x1b' + code)
        self.assertEqual(lcd.keysym('q', 'q', False), b'q')
        self.assertEqual(lcd.keysym('BackSpace', '', False), b'\x7f')

    def test_modifier_transport(self):
        for sym, char, shift, packet in [
                ('Down', '', False, b'\x1b!B'), ('Left', '', True, b'\x1b^D'),
                ('semicolon', ';', False, b'\x1b!;'), ('colon', ':', True, b'\x1b^;'),
                ('J', 'J', True, b'\x1b^j'), ('Return', '', False, b'\x1b!\r'),
                ('space', ' ', True, b'\x1b^ '), ('parenright', ')', True, b'\x1b^0'),
                ('exclam', '!', True, b'\x1b^1'), ('6', '6', False, b'\x1b!6'),
                ('Shift_L', '', False, b''), ('F12', '', False, b'\x1b6')]:
            self.assertEqual(lcd.modified_key(sym, char, shift), packet)

    def test_shifted_x11_digit_row(self):
        for keys in ("!'^+%&/()=", "!@#$%^&*()"):
            for code, (symbol, digit) in enumerate(zip(keys, "1234567890"), 10):
                self.assertEqual(lcd.modified_key(symbol, symbol, True, code),
                                 b'\x1b^' + digit.encode())
        self.assertEqual(lcd.modified_key('plus', '+', True, 21), b'\x1b^+')
        self.assertEqual(lcd.modified_key('3', '3', False, 12), b'\x1b!3')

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
