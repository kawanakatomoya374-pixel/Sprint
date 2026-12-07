#!/usr/bin/env python3
"""SHA-3 / SHAKE against hashlib, ML-KEM-768 against Go's crypto/mlkem (needs GOMLKEM=/path/to/binary built from interop/gomlkem.go; builds mlkem_cmp itself)."""
import hashlib, os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
tmp = tempfile.mkdtemp()
cmp_ = os.path.join(tmp, "mlkem_cmp")
subprocess.check_call(["gcc", "-O2", "-o", cmp_, os.path.join(HERE, "mlkem_cmp.c"), os.path.join(HERE, "..", "c", "mlkem.c")])
def c(*a): return subprocess.check_output([cmp_, *a]).decode().split()
fails = 0
def check(ok, what):
    global fails
    print(("ok   " if ok else "FAIL ") + what)
    fails += (not ok)

for n in (0, 1, 71, 72, 135, 136, 137, 167, 168, 169, 500):
    d = os.urandom(n)
    check(c("sha3", "256", d.hex())[0] == hashlib.sha3_256(d).hexdigest() and c("sha3", "512", d.hex())[0] == hashlib.sha3_512(d).hexdigest()
          and c("sha3", "shake128", d.hex())[0] == hashlib.shake_128(d).hexdigest(300) and c("sha3", "shake256", d.hex())[0] == hashlib.shake_256(d).hexdigest(300), f"SHA-3 / SHAKE of {n} bytes")

go = os.environ.get("GOMLKEM")
if not go:
    print("mlkem: set GOMLKEM=/path/to/gomlkem to compare ML-KEM-768 with Go")
else:
    def g(*a): return subprocess.check_output([go, *a]).decode().split()
    for i in range(30):
        seed = os.urandom(64)
        ek, dk = c("keygen", seed.hex())
        check(g("ek", seed.hex())[0] == ek, f"keygen {i} matches Go")
        gct, gss = g("encaps", ek)
        check(c("decaps", gct, dk)[0] == gss, f"Go ciphertext decapsulates here {i}")
        ct, ss = c("encaps", ek, os.urandom(32).hex())
        check(g("decaps", seed.hex(), ct)[0] == ss, f"our ciphertext decapsulates in Go {i}")
        bad = bytearray(bytes.fromhex(ct)); bad[5 + i] ^= 1
        r = c("decaps", bad.hex(), dk)[0]
        check(r != ss and r == g("decaps", seed.hex(), bad.hex())[0], f"implicit rejection matches Go {i}")
    ek = bytearray(bytes.fromhex(c("keygen", os.urandom(64).hex())[0])); ek[0] = ek[1] = 0xff; ek[1] |= 0x0f
    check(c("encaps", ek.hex(), "00" * 32)[0] == "bad", "an unreduced encapsulation key is refused")
print("mlkem_test:", "all passed" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
