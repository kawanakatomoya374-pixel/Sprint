#!/usr/bin/env python3
"""Regenerates the client-certificate test data in data/interop: a client CA and client leaves (ECDSA P-256, ECDSA P-384, Ed25519, RSA 2048) with their private keys as PKCS#8 PEM."""
import datetime, os
from cryptography import x509
from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID
from cryptography.hazmat.primitives.asymmetric import ec, ed25519, rsa
from cryptography.hazmat.primitives import hashes, serialization as S
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "interop")
nm = lambda cn: x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
NB, NA = datetime.datetime(2024, 1, 1), datetime.datetime(2049, 1, 1)
def mk(key, subj, ikey, issuer, ca=False, algo=hashes.SHA256()):
    b = (x509.CertificateBuilder().subject_name(nm(subj)).issuer_name(nm(issuer)).public_key(key.public_key()).serial_number(x509.random_serial_number())
         .not_valid_before(NB).not_valid_after(NA).add_extension(x509.BasicConstraints(ca=ca, path_length=None), critical=True))
    if not ca: b = b.add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.CLIENT_AUTH]), critical=False)
    return b.sign(ikey, algo)
pem = lambda c: c.public_bytes(S.Encoding.PEM)
w = lambda n, d, mode="wb": open(os.path.join(D, n), mode).write(d)
ck = ec.generate_private_key(ec.SECP256R1()); ca = mk(ck, "Client CA", ck, "Client CA", True); w("clientca.pem", pem(ca))
for name, key in (("ec256", ec.generate_private_key(ec.SECP256R1())), ("ec384", ec.generate_private_key(ec.SECP384R1())), ("ed", ed25519.Ed25519PrivateKey.generate()), ("rsa", rsa.generate_private_key(65537, 2048))):
    w(f"client_{name}.pem", pem(mk(key, f"client {name}", ck, "Client CA")))
    w(f"client_{name}.key", key.private_bytes(S.Encoding.PEM, S.PrivateFormat.PKCS8, S.NoEncryption()))
