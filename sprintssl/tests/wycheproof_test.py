# Project Wycheproof vectors (ECDH P-256/P-384, AES-GCM with 96-bit IVs) against the constant-time EC code and both AES-GCM paths.
# Vectors: pass the directory holding ecdh_secp256r1_test.json, ecdh_secp384r1_test.json, aes_gcm_test.json (testvectors_v1 of C2SP/wycheproof) as argv[1]; skipped when absent.
import hashlib, json, os, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__)); c = os.path.join(here, "..", "c"); inc = ["-I" + c, "-I" + os.path.join(here, "..", "..", "src")]
vec = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("WYCHEPROOF", "")
if not vec or not os.path.isdir(vec): print("wycheproof_test: no vectors (set WYCHEPROOF=dir), skipped"); sys.exit(0)
tmp = tempfile.mkdtemp()
srcs = [os.path.join(here, "wy_cmp.c")] + [os.path.join(c, f) for f in ("bn.c", "aead.c", "hash.c", "legacy.c", "accel.c", "curve25519.c")]
exe = {"accel": os.path.join(tmp, "wy"), "portable": os.path.join(tmp, "wy_port")}
subprocess.check_call(["cc", "-O2"] + inc + ["-o", exe["accel"]] + srcs)
subprocess.check_call(["cc", "-O2", "-DSSL_NO_ACCEL"] + inc + ["-o", exe["portable"]] + srcs)
def run(name, lines): return subprocess.run([exe[name]], input="".join(l + "\n" for l in lines), capture_output=True, text=True, check=True).stdout.split("\n")[:len(lines)]
bad = total = 0
def check(label, ok, tc):
    global bad, total
    total += 1
    if not ok: bad += 1; print("FAIL", label, tc["tcId"], tc.get("comment", ""), tc["flags"], tc["result"])
for bits in (256, 384):
    p = os.path.join(vec, f"ecdh_secp{bits}r1_test.json")
    if not os.path.exists(p): continue
    L = bits // 8; spki = {256: 91, 384: 120}[bits]
    cases = []
    for g in json.load(open(p))["testGroups"]:
        for tc in g["tests"]:
            pub = bytes.fromhex(tc["public"])
            if len(pub) != spki or pub[-(1 + 2 * L)] != 4: continue          # only well-formed SPKI encodings: the rest is an X.509 parser matter
            priv = int(tc["private"], 16) if tc["private"] else 0
            if priv.bit_length() > bits: continue
            cases.append((tc, f"ecdh - {bits} {priv.to_bytes(L, 'big').hex()} {pub[-(1 + 2 * L):].hex()}"))
    out = run("accel", [l for _, l in cases])
    for (tc, _), o in zip(cases, out):
        if tc["result"] == "valid": check(f"ecdh{bits}", o == tc["shared"], tc)
        elif tc["result"] == "invalid": check(f"ecdh{bits}", o == "ERR", tc)
        else: check(f"ecdh{bits}", o == "ERR" or o == tc["shared"], tc)
    print(f"ecdh P-{bits}: {len(cases)} vectors")
p = os.path.join(vec, "aes_gcm_test.json")
if os.path.exists(p):
    for name in ("accel", "portable"):
        cases = []
        for g in json.load(open(p))["testGroups"]:
            if g["ivSize"] != 96 or g["keySize"] not in (128, 256) or g["tagSize"] != 128: continue
            for tc in g["tests"]:
                cases.append(tc)
        lines = [f"open {t['key']} {t['iv']} {t['aad'] or '-'} {(t['ct'] + t['tag'])}" for t in cases]
        out = run(name, lines)
        for t, o in zip(cases, out):
            if t["result"] == "valid": check("gcm-open-" + name, o == (t["msg"] or ""), t)
            elif t["result"] == "invalid": check("gcm-open-" + name, o == "ERR", t)
        seal = [t for t in cases if t["result"] == "valid"]
        out = run(name, [f"seal {t['key']} {t['iv']} {t['aad'] or '-'} {t['msg'] or '-'}" for t in seal])
        for t, o in zip(seal, out): check("gcm-seal-" + name, o == t["ct"] + t["tag"], t)
        print(f"aes-gcm {name}: {len(cases)} vectors")
def der_rs(sig):
    """strict DER ECDSA-Sig-Value -> (r, s) or None"""
    try:
        if sig[0] != 0x30: return None
        i = 2
        if sig[1] & 0x80:
            if sig[1] != 0x81 or sig[2] < 128: return None
            i = 3; total = sig[2]
        else: total = sig[1]
        if i + total != len(sig): return None
        out = []
        for _ in range(2):
            if sig[i] != 2: return None
            l = sig[i + 1]
            if l == 0 or l >= 128: return None
            v = sig[i + 2:i + 2 + l]
            if len(v) != l or v[0] & 0x80: return None
            if l > 1 and v[0] == 0 and not v[1] & 0x80: return None
            out.append(int.from_bytes(v, "big")); i += 2 + l
        return tuple(out) if i == len(sig) else None
    except IndexError: return None
p = os.path.join(vec, "x25519_test.json")
if os.path.exists(p):
    cases = [tc for g in json.load(open(p))["testGroups"] for tc in g["tests"] if len(tc["public"]) == 64 and len(tc["private"]) == 64]
    out = run("accel", [f"x25519 - - {t['private']} {t['public']}" for t in cases])
    for t, o in zip(cases, out):
        exp = t["shared"]
        if t["result"] == "valid": check("x25519", o == exp or (set(exp) == {"0"} and o == "ERR"), t)
        elif t["result"] == "invalid": check("x25519", o == "ERR", t)
    print(f"x25519: {len(cases)} vectors")
p = os.path.join(vec, "ed25519_test.json")
if os.path.exists(p):
    cases = [(g["publicKey"]["pk"], tc) for g in json.load(open(p))["testGroups"] for tc in g["tests"]]
    out = run("accel", [f"edverify {pk} {t['msg'] or '-'} {t['sig'] or '-'} -" for pk, t in cases])
    for (pk, t), o in zip(cases, out):
        if t["result"] == "valid": check("ed25519", o == "OK", t)
        elif t["result"] == "invalid": check("ed25519", o == "ERR", t)
    print(f"ed25519 verify: {len(cases)} vectors")
for bits, hs, fn in ((256, "sha256", "ecdsa_secp256r1_sha256_test.json"), (384, "sha384", "ecdsa_secp384r1_sha384_test.json")):
    p = os.path.join(vec, fn)
    if not os.path.exists(p): continue
    cases = []
    for g in json.load(open(p))["testGroups"]:
        pub = g["publicKey"]["uncompressed"]
        for tc in g["tests"]:
            rs = der_rs(bytes.fromhex(tc["sig"]))
            dg = getattr(hashlib, hs)(bytes.fromhex(tc["msg"])).hexdigest()
            if rs is None:
                cases.append((tc, None)); continue
            L = bits // 8
            if rs[0] >= 1 << (8 * L) or rs[1] >= 1 << (8 * L): cases.append((tc, None)); continue
            cases.append((tc, f"ecverify - {bits} {pub} {dg}:{rs[0].to_bytes(L, 'big').hex()}:{rs[1].to_bytes(L, 'big').hex()}"))
    todo = [l for _, l in cases if l]
    out = iter(run("accel", todo))
    for tc, l in cases:
        o = next(out) if l else "ERR"
        if tc["result"] == "valid": check(f"ecdsa{bits}", o == "OK", tc)
        elif tc["result"] == "invalid": check(f"ecdsa{bits}", o == "ERR", tc)
    print(f"ecdsa P-{bits} verify: {len(cases)} vectors")
print(f"wycheproof_test: {total} checks, {bad} failures"); sys.exit(1 if bad else 0)
