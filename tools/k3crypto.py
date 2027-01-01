#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Optional stateless K3VM crypto peripheral. No IP, TCP or TLS endpoint."""
from contextlib import contextmanager
import hashlib
import hmac
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import warnings

from cryptography import x509
from cryptography.exceptions import InvalidSignature, InvalidTag, UnsupportedAlgorithm
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa, x25519
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.x509.verification import PolicyBuilder, Store, VerificationError
from cryptography.utils import CryptographyDeprecationWarning

LIMIT = 24576


def field(data):
    n = int.from_bytes(data[:2], 'big')
    if not n or n + 2 > len(data):
        raise ValueError('invalid field')
    return data[2:2+n], data[2+n:]


def system_store():
    # Use the same trust anchors as the host, without initiating a connection.
    path = ssl.get_default_verify_paths().cafile
    if not path:
        raise ValueError('missing system CA bundle')
    with warnings.catch_warnings():
        warnings.simplefilter('ignore', CryptographyDeprecationWarning)
        roots = x509.load_pem_x509_certificates(Path(path).read_bytes())
    return Store(roots)


def verify_chain(data, store):
    if store is None:
        raise ValueError('no trust anchors')
    name, data = field(data)
    chain = []
    while data:
        der, data = field(data)
        if len(chain) == 8:
            raise ValueError('too many certificates')
        chain.append(x509.load_der_x509_certificate(der))
    if not chain:
        raise ValueError('empty chain')
    server = x509.DNSName(name.decode('ascii'))
    verifier = PolicyBuilder().store(store).build_server_verifier(server)
    verifier.verify(chain[0], chain[1:])
    return chain[0].public_key().public_bytes(serialization.Encoding.DER,
                                             serialization.PublicFormat.SubjectPublicKeyInfo)


def verify_signature(data):
    algorithm = data[0]
    public, data = field(data[1:])
    signature, message = field(data)
    key = serialization.load_der_public_key(public)
    if algorithm == 1 and isinstance(key, ec.EllipticCurvePublicKey) and isinstance(key.curve, ec.SECP256R1):
        key.verify(signature, message, ec.ECDSA(hashes.SHA256()))
    elif algorithm == 2 and isinstance(key, rsa.RSAPublicKey) and key.key_size >= 2048:
        key.verify(signature, message, padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32),
                   hashes.SHA256())
    else:
        raise ValueError('invalid signature scheme')
    return b''


def execute(packet, store):
    op, data = packet[0], packet[1:]
    if op == 1 and not data:
        return os.urandom(32)
    if op == 2 and len(data) == 32:
        return x25519.X25519PrivateKey.from_private_bytes(data).public_key().public_bytes_raw()
    if op == 3 and len(data) == 64:
        key = x25519.X25519PrivateKey.from_private_bytes(data[:32])
        return key.exchange(x25519.X25519PublicKey.from_public_bytes(data[32:]))
    if op == 4:
        return hashlib.sha256(data).digest()
    if op == 5 and len(data) >= 32:
        return hmac.digest(data[:32], data[32:], 'sha256')
    if op in (6, 7) and len(data) >= 30:
        cipher = AESGCM(data[:16])
        aad, payload = field(data[28:])
        return (cipher.encrypt if op == 6 else cipher.decrypt)(data[16:28], payload, aad)
    if op == 8:
        return verify_chain(data, store)
    if op == 9 and data:
        return verify_signature(data)
    raise ValueError('invalid primitive request')


def serve(channel, store):
    while packet := channel.recv(LIMIT + 2):
        try:
            if len(packet) > LIMIT + 1:
                raise ValueError('request too large')
            result = execute(packet, store)
            if len(result) > LIMIT:
                raise ValueError('reply too large')
            reply = b'\x01' + result
        except (ValueError, InvalidTag, InvalidSignature, VerificationError, UnsupportedAlgorithm):
            reply = b'\0'
        channel.sendall(reply)


@contextmanager
def accelerator():
    client, server = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    with client, server:
        fd = server.fileno()
        with subprocess.Popen([sys.executable, '-B', __file__, str(fd)], pass_fds=(fd,),
                              stdin=subprocess.DEVNULL, start_new_session=True) as device:
            server.close()
            try:
                yield client.fileno()
            finally:
                client.close()
                try:
                    device.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    device.terminate()
                    device.wait()


if __name__ == '__main__':
    with socket.socket(fileno=int(sys.argv[1])) as channel:
        try:
            anchors = system_store()
        except (OSError, ValueError, UnsupportedAlgorithm):
            # The RNG is also used by DNS and TCP independently of HTTPS.
            print('K3Crypto: no usable CA bundle, certificate checks will fail', file=sys.stderr)
            anchors = None
        serve(channel, anchors)
