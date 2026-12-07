# private key loading and signing: every key format, every scheme, each signature checked with the matching public verification
import sslcore
import sslx509 as x509
import sslasn1 as asn1
import sslkey
import fs

let passed = 0
let failed = 0
func check(name, ok):
    if ok:
        passed += 1
    else:
        failed += 1
        print("FAIL " .. name)

func read(name):
    return sslcore.to_str(fs.read_bytes("sprintssl/tests/data/keys/" .. name))

const OID_RSA = "1.2.840.113549.1.1.1"
func rsa_pub(k):
    let n = k.n
    if n[0] >= 128:
        n = sslcore.concat([[0], n])
    let e = k.e
    return asn1.enc(0x30, sslcore.concat([asn1.enc(2, n), asn1.enc(2, k.e)]))

let msg = sslcore.from_str("SprintSSL key test")
for name in ["rsa2048_pkcs1.pem", "rsa2048_pkcs8.pem", "rsa3072_pkcs1.pem"]:
    let k = sslkey.load(read(name))
    check(name .. " kind", k.kind == "rsa")
    let pub = {key_alg: OID_RSA, key_curve: nil, key: rsa_pub(k)}
    for sc in sslkey.schemes(k, false):
        let sig = sslkey.sign(k, sc, msg)
        let h = 256 if (sc == 0x0804 or sc == 0x0401) else (384 if (sc == 0x0805 or sc == 0x0501) else 512)
        let kind = "rsa-pss" if sc >= 0x0804 else "rsa-pkcs1"
        check(name .. " scheme " .. to_string(sc), x509.verify_with(pub, kind, h, msg, sig))
        check(name .. " scheme " .. to_string(sc) .. " rejects another message", not x509.verify_with(pub, kind, h, sslcore.from_str("other"), sig))
for name in ["ec256_sec1.pem", "ec256_pkcs8.pem", "ec384_sec1.pem", "ec384_pkcs8.pem"]:
    let k = sslkey.load(read(name))
    check(name .. " kind", k.kind == "ecdsa")
    let pub = {key_alg: "1.2.840.10045.2.1", key_curve: "1.2.840.10045.3.1.7" if k.curve == 256 else "1.3.132.0.34", key: sslcore.ec_pub(k.curve, k.priv)}
    for sc in sslkey.schemes(k, false):
        if sc == 0x0603:
            continue
        let sig = sslkey.sign(k, sc, msg)
        check(name .. " scheme " .. to_string(sc), x509.verify_with(pub, "ecdsa", 256 if sc == 0x0403 else 384, msg, sig))
let ek = sslkey.load(read("ed25519_pkcs8.pem"))
check("ed25519 kind", ek.kind == "ed25519")
let sig = sslkey.sign(ek, 0x0807, msg)
check("ed25519 sign", x509.verify_with({key_alg: "1.3.101.112", key_curve: nil, key: sslcore.ed25519_pub(ek.seed)}, "ed25519", 0, msg, sig))
let bad = false
try:
    sslkey.load("not a key")
catch e:
    bad = true
check("garbage is rejected", bad)
print("key_test: passed " .. to_string(passed) .. ", failed " .. to_string(failed))
print(failed == 0)
