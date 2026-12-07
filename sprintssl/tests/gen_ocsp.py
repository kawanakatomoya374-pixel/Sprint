# makes the OCSP test data in data/ocsp: a CA, a server certificate and stapled responses (good, revoked, expired, wrong serial, delegated responder, bad signature)
import datetime, os, hashlib
from cryptography import x509
from cryptography.x509 import ocsp
from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "ocsp")
os.makedirs(OUT, exist_ok=True)
NOW = datetime.datetime(2026, 6, 1, 12, 0, 0)
def nm(cn): return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
def pem(c): return c.public_bytes(serialization.Encoding.PEM)
def w(name, data):
    open(os.path.join(OUT, name), "wb" if isinstance(data, bytes) else "w").write(data)

def cert(subj, key, issuer, ikey, ca=False, san=None, eku=None, serial=None):
    b = (x509.CertificateBuilder().subject_name(nm(subj)).issuer_name(nm(issuer)).public_key(key.public_key())
         .serial_number(serial or x509.random_serial_number()).not_valid_before(NOW - datetime.timedelta(days=30)).not_valid_after(NOW + datetime.timedelta(days=300))
         .add_extension(x509.BasicConstraints(ca=ca, path_length=None), critical=True))
    if san: b = b.add_extension(x509.SubjectAlternativeName([x509.DNSName(san)]), critical=False)
    if eku: b = b.add_extension(x509.ExtendedKeyUsage([eku]), critical=False)
    return b.sign(ikey, hashes.SHA256())

ca_key = ec.generate_private_key(ec.SECP256R1())
ca = cert("OCSP Test CA", ca_key, "OCSP Test CA", ca_key, ca=True)
leaf_key = ec.generate_private_key(ec.SECP256R1())
leaf = cert("interop.test", leaf_key, "OCSP Test CA", ca_key, san="interop.test")
resp_key = ec.generate_private_key(ec.SECP256R1())
resp_cert = cert("OCSP Test Responder", resp_key, "OCSP Test CA", ca_key, eku=ExtendedKeyUsageOID.OCSP_SIGNING)
other = cert("other.test", ec.generate_private_key(ec.SECP256R1()), "OCSP Test CA", ca_key, san="other.test")

def resp(c, status, key=None, responder=None, this=NOW - datetime.timedelta(hours=1), nxt=NOW + datetime.timedelta(days=3), algo=hashes.SHA1(), reason=None):
    b = ocsp.OCSPResponseBuilder().add_response(cert=c, issuer=ca, algorithm=algo, cert_status=status, this_update=this, next_update=nxt,
                                                revocation_time=NOW - datetime.timedelta(days=1) if status == ocsp.OCSPCertStatus.REVOKED else None,
                                                revocation_reason=x509.ReasonFlags.key_compromise if status == ocsp.OCSPCertStatus.REVOKED else None)
    b = b.responder_id(ocsp.OCSPResponderEncoding.NAME, responder or ca)
    if responder is not None: b = b.certificates([responder])
    return b.sign(key or ca_key, hashes.SHA256()).public_bytes(serialization.Encoding.DER)

G = ocsp.OCSPCertStatus.GOOD
w("ca.pem", pem(ca)); w("leaf.pem", pem(leaf))
w("leaf.key", leaf_key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
w("good.der", resp(leaf, G))
w("good256.der", resp(leaf, G, algo=hashes.SHA256()))
w("revoked.der", resp(leaf, ocsp.OCSPCertStatus.REVOKED))
w("expired.der", resp(leaf, G, this=NOW - datetime.timedelta(days=10), nxt=NOW - datetime.timedelta(days=3)))
w("wrong_cert.der", resp(other, G))
w("delegated.der", resp(leaf, G, key=resp_key, responder=resp_cert))
rogue = ec.generate_private_key(ec.SECP256R1())
rogue_cert = cert("Rogue", rogue, "Rogue", rogue, eku=ExtendedKeyUsageOID.OCSP_SIGNING)
w("rogue.der", resp(leaf, G, key=rogue, responder=rogue_cert))
bad = bytearray(resp(leaf, G)); bad[-5] ^= 1
w("badsig.der", bytes(bad))
w("sha1_vectors.txt", "\n".join(hashlib.sha1(bytes(range(n))).hexdigest() for n in (0, 1, 55, 56, 64, 200)))
print("ok")
