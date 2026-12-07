"""RSA CRT private operation: compared with Python's pow() on freshly generated keys (openssl genrsa), edge messages included; under valgrind the secret values are marked undefined (ctgrind)"""
import os, re, shutil, subprocess, sys, random, tempfile
here = os.path.dirname(os.path.abspath(__file__))
if not shutil.which("openssl"):
    print("rsa_test: openssl not found, skipped"); sys.exit(0)
T = tempfile.mkdtemp()
def build(name, extra):
    exe = os.path.join(T, name)
    subprocess.check_call(["cc", "-g", "-O1", *extra, "-I" + os.path.join(here, "..", "c"), "-I" + os.path.join(here, "..", "..", "src"), "-o", exe, os.path.join(here, "rsa_cmp.c")] +
                          [os.path.join(here, "..", "c", f) for f in ("bn.c", "hash.c", "legacy.c", "aead.c", "accel.c")])
    return exe
exe = build("rsa", [])
valgrind = shutil.which("valgrind")
exe_ct = build("rsa_ct", ["-DSSL_CTGRIND"]) if valgrind else None
def key(bits):
    pem = subprocess.check_output(["openssl", "genrsa", str(bits)], stderr=subprocess.DEVNULL)
    t = subprocess.run(["openssl", "rsa", "-text", "-noout"], input=pem, capture_output=True).stdout.decode()
    def g(name):
        m = re.search(name + r":\s*((?:[0-9a-f:\s])+?)\n[a-zA-Z]", t + "\nx", re.S)
        return int(re.sub(r"[^0-9a-f]", "", m.group(1)), 16)
    return g("modulus"), 65537, g("prime1"), g("prime2"), g("exponent1"), g("exponent2"), g("coefficient"), g("privateExponent")
bad = 0; cases = 0
for bits in (1024, 2048, 3072, 4096):
    for _ in range(2 if bits < 4096 else 1):
        n, e, p, q, dp, dq, qi, d = key(bits)
        L = bits // 8
        h = lambda v, l=None: format(v, "0%dx" % ((l or (v.bit_length() + 7) // 8) * 2))
        for m in (random.randrange(n), 0, 1, 2, n - 1, p, q):
            args = [h(n, L), h(e), h(p, L // 2), h(q, L // 2), h(dp, L // 2), h(dq, L // 2), h(qi, L // 2), h(m, L)]
            r = subprocess.run([exe] + args, capture_output=True).stdout.decode().strip()
            cases += 1
            if r != h(pow(m, d, n), L): bad += 1; print("MISMATCH", bits, m)
        if exe_ct and bits <= 2048:
            args = [h(n, L), h(e), h(p, L // 2), h(q, L // 2), h(dp, L // 2), h(dq, L // 2), h(qi, L // 2), h(random.randrange(n), L)]
            v = subprocess.run(["valgrind", "-q", "--error-exitcode=9", exe_ct] + args, capture_output=True)
            cases += 1
            if v.returncode != 0: bad += 1; print("ctgrind:", v.stderr.decode()[:800])
shutil.rmtree(T)
print(f"rsa_test: {cases} cases, {bad} failures")
sys.exit(1 if bad else 0)
