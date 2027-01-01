#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Attach K3VM to a private Ethernet segment and a user-mode NAT router."""
from contextlib import contextmanager
from pathlib import Path
import signal
import socket
import subprocess
import sys


@contextmanager
def gateway(capture=None):
    # A machine-less QEMU hub connects two network backends. There is
    # no QEMU guest, guest CPU, firmware, disk, monitor or host forwarding.
    guest, wire = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
    with guest, wire:
        command = ['qemu-system-x86_64', '-nodefaults', '-no-user-config',
                   '-machine', 'none', '-display', 'none', '-monitor', 'none',
                   '-serial', 'none', '-netdev',
                   f'dgram,id=wire,local.type=fd,local.str={wire.fileno()}',
                   '-netdev', 'user,id=nat,ipv6=off,net=10.0.2.0/24,host=10.0.2.2',
                   '-netdev', 'hubport,id=guestport,hubid=0,netdev=wire',
                   '-netdev', 'hubport,id=uplink,hubid=0,netdev=nat']
        if capture:
            path = str(capture.resolve()).replace(',', ',,')
            command.extend(['-object', 'filter-dump,id=frames,netdev=wire,file=' + path])
        with subprocess.Popen(command, pass_fds=(wire.fileno(),), start_new_session=True,
                              stdin=subprocess.DEVNULL) as router:
            wire.close()
            try:
                yield guest.fileno()
                if router.poll() is not None:
                    raise RuntimeError('network gateway exited unexpectedly')
            finally:
                if router.poll() is None:
                    router.terminate()
                    try:
                        router.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        router.kill()


@contextmanager
def devices(capture=None):
    """Attach the same Ethernet and optional crypto devices to either console."""
    try:
        from k3crypto import accelerator
    except ImportError:
        print('K3Crypto unavailable. HTTPS requires Python cryptography with X.509 verification.', file=sys.stderr)
        with gateway(capture) as fd:
            yield ['--net-fd', str(fd)], (fd,)
    else:
        with gateway(capture) as fd, accelerator() as crypto:
            yield ['--net-fd', str(fd), '--crypto-fd', str(crypto)], (fd, crypto)


def main():
    # Ctrl-] is VINTR while K3VM owns the terminal. Only the VM handles it.
    signal.signal(signal.SIGINT, signal.SIG_IGN)
    vm = Path(__file__).resolve().parents[1]/'build/k3vm'
    with devices() as (options, fds):
        return subprocess.call([vm, *options, *sys.argv[1:]], pass_fds=fds)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError) as exc:
        sys.exit(f'K3NIC: {exc}')
