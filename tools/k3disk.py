#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Offline, read-only inspection of K-THREE disks."""
import fcntl
import os
import stat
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
