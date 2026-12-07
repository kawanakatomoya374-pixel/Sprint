# makes data/p521: a P-521 CA, a P-521 server certificate and a P-256 one signed by the P-521 CA (SHA-512 ECDSA signatures)
import datetime, os
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "p521"); os.makedirs(OUT, exist_ok=True)
NOW = datetime.datetime(2026, 1, 1)
def nm(cn): return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
def cert(subj, key, issuer, ikey, ca=False, san=None):
    b = (x509.CertificateBuilder().subject_name(nm(subj)).issuer_name(nm(issuer)).public_key(key.public_key()).serial_number(x509.random_serial_number())
         .not_valid_before(NOW).not_valid_after(NOW + datetime.timedelta(days=3650)).add_extension(x509.BasicConstraints(ca=ca, path_length=None), critical=True))
    if san: b = b.add_extension(x509.SubjectAlternativeName([x509.DNSName(san)]), critical=False)
    return b.sign(ikey, hashes.SHA512())
def w(n, d): open(os.path.join(OUT, n), "wb").write(d)
def pem(c): return c.public_bytes(serialization.Encoding.PEM)
def key(k): return k.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
ca_k = ec.generate_private_key(ec.SECP521R1()); ca = cert("P-521 Test CA", ca_k, "P-521 Test CA", ca_k, ca=True)
k5 = ec.generate_private_key(ec.SECP521R1()); k2 = ec.generate_private_key(ec.SECP256R1())
w("ca.pem", pem(ca)); w("leaf521.pem", pem(cert("interop.test", k5, "P-521 Test CA", ca_k, san="interop.test"))); w("leaf521.key", key(k5))
w("leaf256.pem", pem(cert("interop.test", k2, "P-521 Test CA", ca_k, san="interop.test"))); w("leaf256.key", key(k2))
