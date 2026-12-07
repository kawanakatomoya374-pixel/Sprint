#!/usr/bin/env python3
"""Test vectors for the Brotli and Zstandard decoders (RFC 8879 certificate compression): sprintssl/tests/data/compress/<name>.raw + .br / .zst.
   Needs the 'brotli' and 'zstandard' Python packages. Run: python3 sprintssl/tests/gen_compress.py"""
import brotli, zstandard, os, random
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "compress")
os.makedirs(D, exist_ok=True)
random.seed(2024)
words = "the quick brown fox jumps over a lazy dog and certificate authority trust chain international government information university department".split()
def prose(n):
    out, t = [], 0
    while t < n:
        w = random.choice(words); out.append(w); t += len(w) + 1
    return " ".join(out).encode()[:n]
rnd = random.Random(7)
def rbytes(n): return bytes(rnd.randrange(256) for _ in range(n))
cases = {
    "empty": b"", "one": b"z", "rle": b"a" * 3000, "prose2k": prose(2000), "prose20k": prose(20000),
    "cert": b"".join(rbytes(rnd.randrange(20, 60)) + b"MIIB" + prose(30) for _ in range(30)),
    "utf8": ("日本語のテキスト、証明書の圧縮。Привет мир. " * 40).encode(),
    "random1k": rbytes(1000),
}
for name, data in cases.items():
    open(os.path.join(D, name + ".raw"), "wb").write(data)
    open(os.path.join(D, name + ".br"), "wb").write(brotli.compress(data, quality=11, lgwin=18))
    open(os.path.join(D, name + ".br0"), "wb").write(brotli.compress(data, quality=1, lgwin=16))
    open(os.path.join(D, name + ".zst"), "wb").write(zstandard.ZstdCompressor(level=19, write_checksum=True).compress(data))
    open(os.path.join(D, name + ".zst1"), "wb").write(zstandard.ZstdCompressor(level=1).compress(data))
print("wrote", len(os.listdir(D)), "files")
