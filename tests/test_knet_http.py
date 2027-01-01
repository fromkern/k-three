#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Opt-in live Trinitas HTTP download and independent Ethernet verification."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import struct
from test_knet_gateway import (HOST, PUBLIC, capture_guest, check_vmlinux,
                               frames, require, valid_sum, watch_points)


def tcp_streams(capture, port=80):
    """Reassemble both directions. Check retransmissions for byte identity."""
    client = server = None
    bases = {}
    data = {True: bytearray(), False: bytearray()}
    fin = {}
    fin_ack = set()
    connected = False
    dns = None
    answers = b''
    packets = 0
    for frame in frames(capture):
        if frame[12:14] != b'\x08\0':
            continue
        ip = frame[14:]
        n = int.from_bytes(ip[2:4], 'big')
        require(28 <= n <= len(ip) and ip[0] == 69 and valid_sum(ip[:20]), 'IP checksum')
        src, dst, msg = ip[12:16], ip[16:20], ip[20:n]
        pseudo = ip[12:20] + bytes([0, ip[9]]) + len(msg).to_bytes(2, 'big')
        if ip[9] == 17:
            sport, dport, length, check = struct.unpack_from('!HHHH', msg)
            require(length == len(msg) and (valid_sum(pseudo + msg) if check else dst == HOST),
                    'UDP checksum')
            if src == HOST and dst == PUBLIC and dport == 53:
                require(msg[20:] == b'\x07example\x03com\0\0\1\0\1', 'wrong DNS question')
                dns = (sport, msg[8:10])
            if src == PUBLIC and dst == HOST and sport == 53:
                require((dport, msg[8:10]) == dns and msg[10] >= 128 and not msg[11] & 15 and
                        msg[20:37] == b'\x07example\x03com\0\0\1\0\1', 'wrong DNS response')
                answers = msg[20:]
            continue
        require(ip[9] == 6 and len(msg) >= 20 and valid_sum(pseudo + msg), 'TCP checksum')
        sport, dport, seq, ack, offset, flags = struct.unpack_from('!HHIIBB', msg)
        h = (offset >> 4) * 4
        require(20 <= h <= len(msg) and not flags & 4, 'invalid or reset TCP connection')
        outgoing = src == HOST
        if not client:
            require(outgoing and flags == 2 and dport == port and b'\0\4' + dst in answers,
                    'first SYN did not use the DNS answer')
            client, server = (src, sport), (dst, dport)
        require(((src, sport), (dst, dport)) == ((client, server) if outgoing else (server, client)),
                'unexpected TCP endpoints')
        packets += 1
        if flags & 2:
            require(flags == (2 if outgoing else 18) and h == len(msg), 'bad TCP handshake')
            if not outgoing:
                require(ack == bases[True], 'SYN-ACK did not acknowledge SYN')
            seq = (seq + 1) % 2**32
            require(bases.setdefault(outgoing, seq) == seq, 'changed initial sequence')
        elif not connected:
            require(outgoing and flags == 16 and seq == bases[True] and
                    ack == bases.get(False) and h == len(msg), 'missing final handshake ACK')
            connected = True
        if flags & 16:
            sent = (ack - bases[not outgoing]) % 2**32
            require(sent <= len(data[not outgoing]) + int((not outgoing) in fin), 'ACK for unsent data')
            if fin.get(not outgoing) == ack:
                fin_ack.add(not outgoing)
        elif not outgoing or not flags & 2:
            raise AssertionError('missing ACK')
        buf = data[outgoing]
        pos = (seq - bases[outgoing]) % 2**32
        body = msg[h:]
        if body:
            require(pos <= len(buf), 'TCP sequence gap')
            overlap = min(len(buf) - pos, len(body))
            require(buf[pos:pos+overlap] == body[:overlap], 'conflicting retransmission')
            buf.extend(body[overlap:])
        if flags & 1:
            require(pos + len(body) == len(buf), 'FIN before data')
            fin[outgoing] = (seq + len(body) + 1) % 2**32
    require(connected and fin_ack == {True, False}, 'incomplete TCP connection')
    return bytes(data[True]), bytes(data[False]), packets


def http_body(response):
    headers, split, content = response.partition(b'\r\n\r\n')
    require(split and headers.startswith((b'HTTP/1.1 200 ', b'HTTP/1.0 200 ')), 'expected HTTP 200')
    fields = {}
    for line in headers.split(b'\r\n')[1:]:
        name, value = line.split(b':', 1)
        fields[name.lower()] = value.strip().lower()
    if b'transfer-encoding' in fields:
        require(fields[b'transfer-encoding'] == b'chunked' and b'content-length' not in fields,
                'unsupported framing')
        stream, chunks = io.BytesIO(content), []
        while True:
            n = int(stream.readline().split(b';', 1)[0], 16)
            if not n:
                require(stream.read().endswith(b'\r\n'), 'missing chunk terminator')
                return b''.join(chunks)
            chunks.append(stream.read(n))
            require(len(chunks[-1]) == n and stream.read(2) == b'\r\n', 'truncated chunk')
    if b'content-length' in fields:
        require(len(content) == int(fields[b'content-length']), 'wrong body length')
    return content


def tls_records(data):
    types = []
    while data:
        require(len(data) >= 5 and data[1:3] in (b'\x03\x01', b'\x03\x03'), 'bad TLS header')
        kind, n = data[0], int.from_bytes(data[3:5], 'big')
        require(0 < n <= 16640 and n <= len(data) - 5, 'bad TLS length')
        require(kind in (20, 22, 23), 'TLS alert or unknown record')
        if kind == 23:
            require(n >= 17, 'missing GCM tag')
        types.append(kind)
        data = data[5 + n:]
    return types


def reject_chain(args, pcs, apps):
    """Isolate trust in this test process. Never modify the host CA store."""
    import os
    from unittest.mock import patch
    from test_k3crypto import certificate, ec, serialization

    key = ec.generate_private_key(ec.SECP256R1())
    unrelated = certificate('Private test root', key, None, key, True)
    pem = args.output/'test-only-root.pem'
    pem.write_bytes(unrelated.public_bytes(serialization.Encoding.PEM))

    def denied(run):
        reply = run(b'wget https://example.com')
        require(reply == b'wget: TLS certificate verification failed\n' and
                run(b'echo $?') == b'1\n', repr(reply))
        run(b'cat index.html')
        require(run(b'echo $?') != b'0\n', 'unverified output created')
        return {}

    with patch.dict(os.environ, SSL_CERT_FILE=str(pem.resolve())):
        result = capture_guest(args, pcs, denied, apps, crypto=True)
    hits = result['hits']
    require(hits['fn_tls_start'] == 1 and hits['fn_knet_crypto_call'] and
            not hits['fn_tls_write'] and not hits['fn_tls_read'], 'TLS rejection trace')
    sent = []
    for frame in frames(args.output/'wire.pcap'):
        if frame[12:14] != b'\x08\0':
            continue
        ip = frame[14:]
        if ip[9] != 6 or ip[12:16] != HOST:
            continue
        msg = ip[20:int.from_bytes(ip[2:4], 'big')]
        require(int.from_bytes(msg[2:4], 'big') == 443, 'HTTP downgrade')
        body = msg[msg[12] // 16 * 4:]
        if body:
            sent.append(body)
    require(sent and tls_records(sent[0]) == [22] and sent[0][5] == 1 and
            all(body == sent[0] for body in sent), 'unexpected payload after ClientHello')
    (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    print('PASS: unrelated trust root rejected before HTTP or file creation')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--reject-chain', action='store_true', help='verify rejection with an unrelated CA')
    mode.add_argument('--https', action='store_true', help='require guest TLS 1.3 on port 443')
    mode.add_argument('--local', action='store_true', help='only use a temporary loopback HTTP server')
    args = parser.parse_args()
    out = args.out.resolve()
    args.output.mkdir(parents=True)
    args.image = out/'vmlinux.k3b'
    args.vmlinux = out/'vmlinux'
    args.map = out/'vmlinux.map.json'
    kernel, init = [json.loads((out/(n+'.map.json')).read_bytes()) for n in ('vmlinux', 'init')]
    check_vmlinux(args, watch_points(kernel, init))
    symbols = {'fn_start_kernel', 'fn_knet_tcp_connect', 'fn_knet_tcp_input', 'fn_knet_tcp_emit',
               'fn_knet_tcp_read', 'fn_knet_tcp_write', 'fn_knet_tcp_close'}
    if args.https or args.reject_chain:
        symbols.add('fn_knet_crypto_call')
    pcs = {}
    for line in (out/'System.map').read_text().splitlines():
        pc, kind, name = line.split()
        if name in symbols:
            require(name not in pcs and kind.lower() == 't', name)
            pcs[name] = int(pc, 16)
    require(set(pcs) == symbols, 'missing TCP symbols')
    apps = ('fn_knet_lookup', 'fn_knet_wget')
    if args.https or args.reject_chain:
        apps += ('fn_tls_start', 'fn_tls_write', 'fn_tls_read', 'fn_tls_stop')
    pcs.update({name: init['exports'][name] for name in apps})
    require(len(set(pcs.values())) == len(pcs), 'ambiguous watch points')

    if args.reject_chain:
        reject_chain(args, pcs, apps)
        return

    if args.local:
        from knet_http_local import check_local
        result = check_local(args, pcs, apps)
        (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
        print('PASS: chunked, truncated, exclusive output and close-delimited HTTP')
        return

    def challenge(run):
        status = run(b'wget https://example.com' if args.https else b'wget http://example.com')
        code = run(b'echo $?')
        require(code == b'0\n', f'wget failed: {status!r}, exit {code!r}')
        if args.https:
            prefix = b'TLS 1.3 verified\n'
            require(status.startswith(prefix), repr(status))
            status = status[len(prefix):]
        size = re.fullmatch(rb'HTTP 200 OK\nSaved index\.html \((\d+) bytes\)\n', status)
        require(size, repr(status))
        page = run(b'cat index.html')
        require(len(page) == int(size[1]) and b'example domain' in page.lower(),
                'missing or incomplete guest file')
        (args.output/'index.html').write_bytes(page)
        return {'bytes': len(page), 'body_sha256': hashlib.sha256(page).hexdigest()}

    result = capture_guest(args, pcs, challenge, apps, crypto=args.https)
    require(all(result['hits'].values()), 'missing guest code execution')
    request, response, packets = tcp_streams(args.output/'wire.pcap', 443 if args.https else 80)
    if args.https:
        client = tls_records(request)
        server = tls_records(response)
        require(client[0] == server[0] == 22 and request[5] == 1 and response[5] == 2,
                'missing ClientHello or ServerHello')
        require(b'example.com' in request[:5 + int.from_bytes(request[3:5], 'big')] and
                client.count(23) >= 2 and server.count(23) >= 2, 'missing SNI or protected traffic')
        require(b'GET / HTTP/' not in request and b'example domain' not in response.lower(),
                'cleartext HTTP on TLS connection')
        result.update(tcp_packets=packets, client_records=client, server_records=server)
        (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
        print('PASS: guest TLS, encrypted transfer and file readback,', result['bytes'], 'bytes')
        return
    require(request.startswith(b'GET / HTTP/1.1\r\nHost: example.com\r\n') and
            request.endswith(b'\r\n\r\n'), 'wrong HTTP request')
    require(http_body(response) == (args.output/'index.html').read_bytes(),
            'guest file differs from captured response')
    result['tcp_packets'] = packets
    (args.output/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    print('PASS: guest HTTP body matches wire capture,', result['bytes'], 'bytes')


if __name__ == '__main__':
    main()
