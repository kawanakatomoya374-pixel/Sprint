# Project Wycheproof vectors (ECDH P-256/P-384, AES-GCM with 96-bit IVs) against the constant-time EC code and both AES-GCM paths.
# Vectors: pass the directory holding ecdh_secp256r1_test.json, ecdh_secp384r1_test.json, aes_gcm_test.json (testvectors_v1 of C2SP/wycheproof) as argv[1]; skipped when absent.
import json, os, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__)); c = os.path.join(here, "..", "c"); inc = ["-I" + c, "-I" + os.path.join(here, "..", "..", "src")]
vec = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("WYCHEPROOF", "")
if not vec or not os.path.isdir(vec): print("wycheproof_test: no vectors (set WYCHEPROOF=dir), skipped"); sys.exit(0)
tmp = tempfile.mkdtemp()
srcs = [os.path.join(here, "wy_cmp.c")] + [os.path.join(c, f) for f in ("bn.c", "aead.c", "hash.c", "accel.c")]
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
print(f"wycheproof_test: {total} checks, {bad} failures"); sys.exit(1 if bad else 0)
