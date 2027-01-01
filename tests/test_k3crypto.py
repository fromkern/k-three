#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Offline checks for K3Crypto. No traffic or trusted root installation."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import socket
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from k3crypto import (accelerator, execute, x509, hashes, ec, rsa, padding, serialization,
                      InvalidTag, InvalidSignature, Store, VerificationError)


def field(value):
    return len(value).to_bytes(2, 'big') + value


def certificate(name, key, issuer, signer, ca, expired=False):
    now = datetime.now(timezone.utc)
    subject = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, name)])
    builder = (x509.CertificateBuilder().subject_name(subject)
               .issuer_name(issuer.subject if issuer else subject).public_key(key.public_key())
               .serial_number(x509.random_serial_number()).not_valid_before(now - timedelta(days=2))
               .not_valid_after(now + timedelta(days=-1 if expired else 1))
               .add_extension(x509.BasicConstraints(ca, None), True)
               .add_extension(x509.SubjectKeyIdentifier.from_public_key(key.public_key()), False)
               .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(signer.public_key()), False)
               .add_extension(x509.KeyUsage(True, False, False, False, False, ca, ca, False, False), True))
    if not ca:
        builder = (builder.add_extension(x509.SubjectAlternativeName([x509.DNSName(name)]), False)
                   .add_extension(x509.ExtendedKeyUsage([x509.ExtendedKeyUsageOID.SERVER_AUTH]), False))
    return builder.sign(signer, hashes.SHA256())


class Primitives(unittest.TestCase):
    def test_trust(self):
        root_key = ec.generate_private_key(ec.SECP256R1())
        root = certificate('Test CA', root_key, None, root_key, True)
        store = Store([root])
        key = ec.generate_private_key(ec.SECP256R1())

        def request(host, expired=False):
            leaf = certificate('test.invalid', key, root, root_key, False, expired)
            return b'\x08' + field(host) + field(leaf.public_bytes(serialization.Encoding.DER))

        name = b'test.invalid'
        with self.assertRaises(ValueError):
            execute(request(name), None)
        public = execute(request(name), store)
        self.assertEqual(public, key.public_key().public_bytes(
            serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo))
        with self.assertRaises(VerificationError):
            execute(request(b'wrong.invalid'), store)
        with self.assertRaises(VerificationError):
            execute(request(name, True), store)
        other = ec.generate_private_key(ec.SECP256R1())
        with self.assertRaises(VerificationError):
            execute(request(name), Store([certificate('Other CA', other, None, other, True)]))

    def test_signatures(self):
        data = b'T27 verification'
        for kind, private in [(1, ec.generate_private_key(ec.SECP256R1())),
                              (2, rsa.generate_private_key(public_exponent=65537, key_size=2048))]:
            public = private.public_key().public_bytes(serialization.Encoding.DER,
                                                        serialization.PublicFormat.SubjectPublicKeyInfo)
            if kind == 1:
                sig = private.sign(data, ec.ECDSA(hashes.SHA256()))
            else:
                sig = private.sign(data, padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32),
                                   hashes.SHA256())
            req = bytes([9, kind]) + field(public) + field(sig) + data
            self.assertEqual(execute(req, None), b'')
            with self.assertRaises(InvalidSignature):
                execute(req + b'!', None)

    def test_record_authentication(self):
        prefix = bytes(range(28)) + field(b'record header')
        message = b'body\0\xff'
        encrypted = execute(b'\x06' + prefix + message, None)
        self.assertEqual(execute(b'\x07' + prefix + encrypted, None), message)
        with self.assertRaises(InvalidTag):
            execute(b'\x07' + prefix + encrypted[:-1] + bytes([encrypted[-1] ^ 1]), None)
        with self.assertRaises(InvalidTag):
            execute(b'\x07' + prefix[:-1] + b'!' + encrypted, None)

    def test_device(self):
        with accelerator() as fd, socket.fromfd(fd, socket.AF_UNIX, socket.SOCK_SEQPACKET) as device:
            device.settimeout(5)
            def request(payload):
                device.sendall(payload)
                return device.recv(24577)
            self.assertEqual(request(b'\xff'), b'\0')
            self.assertEqual(request(b'\x03' + bytes(64)), b'\0')
            first = request(b'\x01')
            self.assertEqual(len(first), 33)
            self.assertNotEqual(request(b'\x01'), first)
            self.assertEqual(request(b'\x04abc'), b'\1' + bytes.fromhex(
                'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'))


if __name__ == '__main__':
    unittest.main()
