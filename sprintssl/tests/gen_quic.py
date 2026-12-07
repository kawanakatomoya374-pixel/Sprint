# QUIC packet-protection vectors made with python's cryptography (an independent implementation of RFC 9001 5): data/quic/vectors.txt
import os, random
from cryptography.hazmat.primitives import hashes, hmac
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM, ChaCha20Poly1305
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "data", "quic"); os.makedirs(OUT, exist_ok=True)
def hmac_(k, d, h=hashes.SHA256):
    m = hmac.HMAC(k, h()); m.update(d); return m.finalize()
def extract(salt, ikm): return hmac_(salt, ikm)
def expand(prk, info, n):
    out, t, i = b"", b"", 1
    while len(out) < n:
        t = hmac_(prk, t + info + bytes([i])); out += t; i += 1
    return out[:n]
def label(name, n): l = b"tls13 " + name.encode(); return n.to_bytes(2, "big") + bytes([len(l)]) + l + b"\0"
def keys(secret, klen): return expand(secret, label("quic key", klen), klen), expand(secret, label("quic iv", 12), 12), expand(secret, label("quic hp", klen), klen)
def protect(kind, key, iv, hp, pn, header, payload):
    pn_len = (header[0] & 3) + 1
    need = 4 - pn_len
    if len(payload) + 16 < need + 16: payload = payload + bytes(need - len(payload))
    nonce = bytes(a ^ b for a, b in zip(iv, pn.to_bytes(12, "big")))
    ct = (AESGCM(key) if kind == "aes" else ChaCha20Poly1305(key)).encrypt(nonce, payload, header)
    sample = ct[need:need + 16]
    if kind == "aes":
        e = Cipher(algorithms.AES(hp), modes.ECB()).encryptor(); mask = e.update(sample) + e.finalize()
    else:
        c = Cipher(algorithms.ChaCha20(hp, sample), mode=None).encryptor(); mask = c.update(bytes(5))
    h = bytearray(header); h[0] ^= mask[0] & (15 if header[0] & 128 else 31)
    for i in range(pn_len): h[len(h) - pn_len + i] ^= mask[1 + i]
    return bytes(h) + ct
rnd = random.Random(9); lines = []
SALT = bytes.fromhex("38762cf7f55934b34d179ae6a4c80cadccbb7f0a")
for i in range(40):
    dcid = rnd.randbytes(rnd.randrange(4, 21)); init = extract(SALT, dcid)
    side = rnd.choice(["client", "server"]); sec = expand(init, label(side + " in", 32), 32); k, iv, hp = keys(sec, 16)
    pn_len = rnd.randrange(1, 5); pn = rnd.randrange(0, 1 << (8 * pn_len)) + (rnd.randrange(0, 3) << 32 if i % 5 == 0 else 0)
    long = rnd.random() < 0.5
    first = (0xc0 if long else 0x40) | (pn_len - 1)
    hdr = bytes([first]) + rnd.randbytes(rnd.randrange(6, 30)) + (pn & ((1 << (8 * pn_len)) - 1)).to_bytes(pn_len, "big")
    payload = rnd.randbytes(rnd.choice([0, 1, 3, 10, 100, 1200]))
    lines.append(" ".join(["initial", dcid.hex(), side, str(pn), hdr.hex(), payload.hex() or "-", protect("aes", k, iv, hp, pn, hdr, payload).hex(), str(pn_len)]))
for i in range(30):
    sec = rnd.randbytes(32); kind = "chacha" if i % 2 else "aes"; klen = 32; k, iv, hp = keys(sec, klen)
    pn_len = rnd.randrange(1, 5); pn = rnd.randrange(0, 1 << (8 * pn_len))
    hdr = bytes([0x40 | (pn_len - 1)]) + rnd.randbytes(8) + pn.to_bytes(pn_len, "big")
    payload = rnd.randbytes(rnd.choice([0, 2, 50, 1000]))
    lines.append(" ".join([kind + "256", sec.hex(), "x", str(pn), hdr.hex(), payload.hex() or "-", protect(kind, k, iv, hp, pn, hdr, payload).hex(), str(pn_len)]))
open(os.path.join(OUT, "vectors.txt"), "w").write("\n".join(lines) + "\n")
print(len(lines), "vectors")
