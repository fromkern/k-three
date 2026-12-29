#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Measure untraced K3VM startup through the first supervised Linux prompt."""

import argparse
import fcntl
import hashlib
import os
from pathlib import Path
import re
import select
import statistics
import subprocess
import tempfile
import termios
import time

ROOT = Path(__file__).resolve().parents[1]


def measure(vm, image, disk):
    command = [str(vm), '--control', '--uart-terminal', '--memory-limit', '134217728',
               '--disk', str(disk), '-s', '4000000000', str(image)]
    master, slave = os.openpty()
    try:
        start = time.monotonic()
        with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE,
                              start_new_session=True,
                              preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as guest:
            try:
                uart = bytearray()
                elapsed = None
                while True:
                    left = start + 600 - time.monotonic()
                    if left <= 0 or not select.select([guest.stdout], [], [], left)[0]:
                        raise TimeoutError(f'UART stalled at {uart[-200:]!r}')
                    chunk = os.read(guest.stdout.fileno(), 8192)
                    if not chunk:
                        break
                    uart.extend(chunk)
                    if b'Kernel panic' in uart or b'supervisor failure' in uart:
                        raise RuntimeError(uart[-300:])
                    if elapsed is None and uart.endswith(b'ksh$ '):
                        elapsed = time.monotonic() - start
                        os.write(master, b'kctl halt\r')
                status = guest.wait(timeout=10)
            finally:
                if guest.poll() is None:
                    guest.kill()
    finally:
        os.close(master)
        os.close(slave)
    halt = re.search(rb'status=halted steps=(\d+) pc=(\d+)\n$', uart)
    if (status or elapsed is None or not halt or not uart.startswith(b'Linux version ') or
            b'T27FS: mounted /data' not in uart or b'Trinitas kinit (PID 1)' not in uart or
            b'Trinitas ksh (PID ' not in uart):
        raise RuntimeError(f'unexpected guest session: {uart[-300:]!r}')
    return elapsed, int(halt[1]), hashlib.sha256(uart).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vm', type=Path, default=ROOT/'build/k3vm')
    parser.add_argument('--workdir', type=Path, default=ROOT/'build/trinity/units')
    parser.add_argument('--runs', type=int, default=1)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error('--runs must be positive')
    image = args.workdir/'out/vmlinux.k3b'
    print('Image SHA256', hashlib.sha256(image.read_bytes()).hexdigest(), flush=True)
    times = []
    with tempfile.TemporaryDirectory(prefix='k3-boot-') as directory:
        for i in range(args.runs):
            elapsed, steps, digest = measure(args.vm.resolve(), image, Path(directory)/f'{i}.k3d')
            print(f'Run {i+1}  prompt {elapsed:.3f}s  halt {steps} instructions  UART SHA256 {digest}',
                  flush=True)
            times.append(elapsed)
    print(f'Median time to ksh  {statistics.median(times):.3f}s')


if __name__ == '__main__':
    main()
