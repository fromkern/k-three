#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Offline, read-only inspection of K-THREE disks."""
import zlib

CELLS = 64
SECTOR = 432
SECTORS = {1: 256, 2: 6561}


class DiskError(ValueError):
    """Malformed image or invalid request."""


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
    return payload
