#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Boot KNet on a private Ethernet link. External traffic is opt-in."""
import argparse
from contextlib import nullcontext
import fcntl
import hashlib
import json
import os
from pathlib import Path
import pty
import re
import struct
import subprocess
import sys
import termios
from test_linux_processes import ROOT, check_vmlinux, interact, require, watch_points

sys.path.insert(0, str(ROOT/'tools'))
from k3net import gateway

HOST = bytes([10, 0, 2, 15])
ROUTER = bytes([10, 0, 2, 2])
PUBLIC = bytes([1, 1, 1, 1])
MAC = bytes.fromhex('025427270001')


def frames(path):
    data = path.read_bytes()
    order = {b'\xd4\xc3\xb2\xa1': '<', b'\xa1\xb2\xc3\xd4': '>'}[data[:4]]
    require(struct.unpack_from(order + 'I', data, 20)[0] == 1, 'capture is not Ethernet')
    pos = 24
    while pos < len(data):
        cap, size = struct.unpack_from(order + 'II', data, pos + 8)
        pos += 16
        require(cap == size and 14 <= size <= len(data) - pos, 'bad capture length')
        yield data[pos:pos+size]
        pos += size


def valid_sum(data):
    pairs = struct.iter_unpack('!H', data + bytes(len(data) % 2))
    total = sum(i for i, in pairs)
    while total > 65535:
        total = (total & 65535) + (total >> 16)
    return total == 65535


def verify_wire(path, targets, dns):
    packets, arp, dns_packets = [], [], []
    for frame in frames(path):
        header, ip = frame[:14], frame[14:]
        if header[12:] == b'\x08\x06':
            require(len(ip) >= 28 and ip[:6] == bytes.fromhex('000108000604') and
                    header[6:12] == ip[8:14], 'bad ARP header')
            if ip[6:8] == b'\0\1' and ip[14:18] == HOST and ip[24:28] == ROUTER:
                require(header[:6] == b'\xff'*6 and ip[8:14] == MAC, 'ARP request')
                arp.append('request')
            if ip[6:8] == b'\0\2' and ip[14:18] == ROUTER and ip[24:28] == HOST:
                require(header[:6] == ip[18:24] == MAC, 'ARP response')
                arp.append('reply')
            continue
        require(header[12:] == b'\x08\0' and len(ip) >= 28 and ip[0] == 69, 'bad IPv4 header')
        n = int.from_bytes(ip[2:4], 'big')
        require(28 <= n <= len(ip) and valid_sum(ip[:20]), 'invalid IP length or checksum')
        src, dst, payload = ip[12:16], ip[16:20], ip[20:n]
        require((src == HOST and header[6:12] == MAC) or
                (dst == HOST and header[:6] == MAC), 'incorrect guest address')
        if ip[9] == 1:
            require(valid_sum(payload), 'invalid ICMP checksum')
            packets.append((src, dst, payload))
        elif ip[9] == 17:
            ports = struct.unpack_from('!HHHH', payload)
            pseudo = ip[12:20] + b'\x00\x11' + payload[4:6]
            require(ports[2] == n - 20 and (valid_sum(pseudo + payload) if ports[3] else dst == HOST),
                    'bad UDP length or checksum')
            dns_packets.append((src, dst, ports[:2], payload[8:]))
    require(arp == ['request', 'reply'] * (len(targets) + bool(dns)), 'ARP exchange mismatch')
    require(len(packets) == len(targets) * 2, 'missing ICMP exchange')
    for i, addr in enumerate(targets):
        req, rep = packets[2*i:2*i+2]
        require(req[:2] == (HOST, addr) and rep[:2] == (addr, HOST), 'IP direction')
        require(req[2][:2] == b'\x08\0' and rep[2][:2] == b'\0\0' and
                len(req[2]) == 35 and req[2][4:] == rep[2][4:], 'mismatched Echo payload')
    if dns:
        query, reply = dns_packets
        require(query[:2] == (HOST, PUBLIC) and reply[:2] == (PUBLIC, HOST) and
                query[2][1] == 53 and query[2] == reply[2][::-1], 'DNS direction')
        require(query[3][:2] == reply[3][:2] and query[3][2:4] == b'\1\0' and
                query[3][12:] == b'\x07example\x03com\0\0\1\0\1' and
                reply[3][2] >= 128 and reply[3][3] % 16 == 0 and
                b'\0\4' + dns in reply[3][12:], 'DNS question or answer mismatch')
    else:
        require(not dns_packets, 'unrequested UDP traffic')


def capture_guest(args, pcs, challenge, user_names, *, crypto=False):
    out = args.out.resolve()
    capture = args.output/'wire.pcap'
    trace = args.output/'instructions.log'
    device = nullcontext()
    if crypto:
        from k3crypto import accelerator
        device = accelerator()
    master, slave = pty.openpty()
    try:
        with device as accel, gateway(capture) as fd, trace.open('wb') as err, (args.output/'guest.stdout').open('wb') as log:
            cmd = [ROOT/'build/k3vm', '--control', '--uart-terminal', '--net-fd', str(fd),
                   '--memory-limit', '134217728', '-s', '4000000000']
            fds = (fd,)
            if accel is not None:
                fds += (accel,)
                cmd.extend(['--crypto-fd', str(accel)])
            for pc in pcs.values():
                cmd.extend(['--trace-pc', str(pc)])
            with subprocess.Popen([*cmd, args.image], stdin=slave, stdout=subprocess.PIPE,
                                  stderr=err, pass_fds=fds, start_new_session=True,
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    result = interact(vm, master, log, challenge)
                finally:
                    if vm.poll() is None:
                        vm.kill()
    finally:
        os.close(master)
        os.close(slave)
    hits = dict.fromkeys(pcs, 0)
    previous = 0
    for line in trace.read_text().splitlines():
        fields = dict(token.split('=', 1) for token in line.split())
        step = int(fields['fetched'])
        require(previous < step <= result['instructions'], 'invalid instruction count')
        previous = step
        name = next(k for k in pcs if pcs[k] == int(fields['pc']))
        user = name in user_names
        require(fields['after_mode'] == ('user' if user else 'kernel') and
                (int(fields['after_asid']) > 0) == user, name)
        hits[name] += 1
    result.update(pcs=pcs, hits=hits, sha256={
        f.name: hashlib.sha256(f.read_bytes()).hexdigest()
        for f in [args.image, out/'System.map', out/'init.map.json', capture, trace]})
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--ping', action='store_true', help='also send one Echo to 1.1.1.1')
    parser.add_argument('--dns', action='store_true', help='query example.com at 1.1.1.1')
    args = parser.parse_args()
    out = args.out.resolve()
    args.output.mkdir(parents=True)
    args.image = out/'vmlinux.k3b'
    args.vmlinux = out/'vmlinux'
    args.map = out/'vmlinux.map.json'
    kernel, init = [json.loads((out/(n+'.map.json')).read_bytes()) for n in ('vmlinux', 'init')]
    check_vmlinux(args, watch_points(kernel, init))
    targets = [ROUTER, PUBLIC] if args.ping else [ROUTER]

    def challenge(run):
        result = {}
        for target in targets:
            address = b'.'.join(str(i).encode() for i in target)
            reply = run(b'ping -v -s 27 ' + address)
            require(b'35 bytes from ' + address + b': icmp_seq=1 ttl=' in reply and
                    b'eth0 tx=1 rx=1 requests=1 replies=1\n' in reply and
                    run(b'echo $?') == b'0\n', repr(reply))
        if args.dns:
            reply = run(b'dns example.com 1.1.1.1')
            record = re.fullmatch(rb'example\.com A (\d+\.\d+\.\d+\.\d+)\n', reply)
            require(record and run(b'echo $?') == b'0\n', repr(reply))
            result['dns'] = record[1].decode()
        return result

    pcs = {}
    symbols = {'fn_start_kernel', 'fn_knet_resolve', 'fn_knet_arp_input',
               'fn_knet_eth_send', 'fn_knet_eth_input'}
    for line in (out/'System.map').read_text().splitlines():
        pc, kind, name = line.split()
        if name in symbols:
            require(name not in pcs and kind.lower() == 't', name)
            pcs[name] = int(pc, 16)
    require(set(pcs) == symbols and pcs['fn_start_kernel'] == kernel['exports']['fn_start_kernel'], 'missing gateway test symbols')
    pcs['fn_knet_ping'] = init['exports']['fn_knet_ping']
    pcs['fn_knet_dns'] = init['exports']['fn_knet_dns']
    require(len(set(pcs.values())) == len(pcs), 'ambiguous watch points')
    result = capture_guest(args, pcs, challenge, ('fn_knet_ping', 'fn_knet_dns'))
    hits = result['hits']
    verify_wire(args.output/'wire.pcap', targets, bytes(map(int, result['dns'].split('.'))) if args.dns else None)
    total = len(targets) + args.dns
    require(hits['fn_start_kernel'] == 1 and hits['fn_knet_ping'] == len(targets) and
            hits['fn_knet_dns'] == int(args.dns) and hits['fn_knet_resolve'] == total and
            hits['fn_knet_arp_input'] >= total and hits['fn_knet_eth_send'] >= total*2 and
            hits['fn_knet_eth_input'] >= total, repr(hits))
    (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    print('PASS: guest ARP, Ethernet, IPv4 and ICMP, matched wire capture and VM trace',
          result.get('dns', ''))


if __name__ == '__main__':
    main()
