#!/usr/bin/env python3
"""Regenerates data/policy.pem: one root and a set of leaves/intermediates that exercise the chain policy checks (needs `cryptography`).
Each certificate is stored with a label comment line '# name' before it."""
import datetime, os
from cryptography import x509
from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import hashes, serialization as S
import ipaddress
NB, NA = datetime.datetime(2024, 1, 1), datetime.datetime(2049, 1, 1)
nm = lambda cn: x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
def mk(key, subj, ikey, issuer, exts=(), ca=False, path=None, sans=None):
    b = (x509.CertificateBuilder().subject_name(nm(subj)).issuer_name(nm(issuer)).public_key(key.public_key()).serial_number(x509.random_serial_number())
         .not_valid_before(NB).not_valid_after(NA).add_extension(x509.BasicConstraints(ca=ca, path_length=path), critical=True))
    if sans: b = b.add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address(s)) if s[0].isdigit() else x509.DNSName(s) for s in sans]), critical=False)
    for e, crit in exts: b = b.add_extension(e, critical=crit)
    return b.sign(ikey, hashes.SHA256())
K = lambda: ec.generate_private_key(ec.SECP256R1())
out = []
def add(label, c): out.append(f"# {label}\n" + c.public_bytes(S.Encoding.PEM).decode())
rk = K(); root = mk(rk, "Policy Root", rk, "Policy Root", ca=True); add("root", root)
def leaf(label, issuer_key, issuer_name, sans, exts=()):
    add(label, mk(K(), label, issuer_key, issuer_name, exts, sans=sans))
leaf("good", rk, "Policy Root", ["good.test"])
leaf("clientonly", rk, "Policy Root", ["good.test"], [(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.CLIENT_AUTH]), False)])
leaf("serveronly", rk, "Policy Root", ["good.test"], [(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), False)])
leaf("nosign", rk, "Policy Root", ["good.test"], [(x509.KeyUsage(False, False, True, False, False, False, False, False, False), True)])
leaf("unknowncrit", rk, "Policy Root", ["good.test"], [(x509.UnrecognizedExtension(x509.ObjectIdentifier("1.2.3.4.5"), b"\x05\x00"), True)])
leaf("unknownnoncrit", rk, "Policy Root", ["good.test"], [(x509.UnrecognizedExtension(x509.ObjectIdentifier("1.2.3.4.5"), b"\x05\x00"), False)])
leaf("tldwild", rk, "Policy Root", ["*.com"])
# an intermediate limited to example.test (+ 10.1.0.0/16)
ik = K(); inter = mk(ik, "Constrained CA", rk, "Policy Root", [(x509.NameConstraints([x509.DNSName("example.test"), x509.IPAddress(ipaddress.ip_network("10.1.0.0/16"))], [x509.DNSName("bad.example.test")]), True)], ca=True, path=0)
add("nc_ca", inter)
leaf("nc_ok", ik, "Constrained CA", ["www.example.test"])
leaf("nc_outside", ik, "Constrained CA", ["www.other.test"])
leaf("nc_excluded", ik, "Constrained CA", ["x.bad.example.test"])
leaf("nc_ip_ok", ik, "Constrained CA", ["10.1.2.3"])
leaf("nc_ip_out", ik, "Constrained CA", ["10.2.2.3"])
# an intermediate that is not a CA, and one with pathlen 0 that signs another CA
nk = K(); notca = mk(nk, "Not A CA", rk, "Policy Root", ca=False); add("notca", notca)
leaf("under_notca", nk, "Not A CA", ["good.test"])
pk = K(); p0 = mk(pk, "Path0 CA", rk, "Policy Root", ca=True, path=0); add("p0", p0)
sk = K(); sub = mk(sk, "Sub CA", pk, "Path0 CA", ca=True); add("subca", sub)
leaf("under_subca", sk, "Sub CA", ["good.test"])
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "policy.pem"), "w").write("".join(out))
