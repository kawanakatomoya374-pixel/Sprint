# differential test of ssl_ec_pub / ssl_ecdh (constant-time path) against python's cryptography (OpenSSL)
import os, subprocess, sys, random, tempfile
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization as S
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.join(here, "..", "..")
exe = os.path.join(tempfile.mkdtemp(), "ec_cmp")
subprocess.check_call(["cc", "-O2", "-I" + os.path.join(here, "..", "c"), "-I" + os.path.join(root, "src"), "-o", exe,
                       os.path.join(here, "ec_cmp.c"), os.path.join(here, "..", "c", "bn.c"), os.path.join(here, "..", "c", "hash.c"), os.path.join(here, "..", "c", "legacy.c"), os.path.join(here, "..", "c", "aead.c"), os.path.join(here, "..", "c", "accel.c")])
ORD = {256: 0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551,
       384: 0xffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973,
       521: 0x01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386409}
CURVE = {256: ec.SECP256R1(), 384: ec.SECP384R1(), 521: ec.SECP521R1()}
def raw(pk): return pk.public_bytes(S.Encoding.X962, S.PublicFormat.UncompressedPoint)
rnd = random.Random(1); cases = []
for bits in (256, 384, 521):
    n = ORD[bits]; L = (bits + 7) // 8
    privs = [1, 2, 3, 15, 16, 255, n - 1, n - 2, (1 << (bits - 1)), (1 << (bits - 1)) - 1, (1 << 64) + 5]
    privs += [rnd.randrange(1, n) for _ in range(150)]
    privs += [rnd.randrange(1, 1 << rnd.randrange(1, bits)) % n or 1 for _ in range(40)]   # many leading zero bytes
    for d in privs:
        peer = ec.generate_private_key(CURVE[bits])
        cases.append((bits, d, raw(peer.public_key()), peer))
inp = "".join(f"{b} {d.to_bytes((b + 7) // 8, 'big').hex()} {pk.hex()}\n" for b, d, pk, _ in cases)
out = subprocess.run([exe], input=inp, capture_output=True, text=True, check=True).stdout.splitlines()
bad = 0
for (b, d, pk, peer), line in zip(cases, out):
    k = ec.derive_private_key(d, CURVE[b])
    exp = raw(k.public_key()).hex() + " " + k.exchange(ec.ECDH(), peer.public_key()).hex()
    if line != exp: bad += 1; print("MISMATCH", b, hex(d))
print(f"ec_ct_test: {len(cases)} cases, {bad} mismatches"); sys.exit(1 if bad else 0)
