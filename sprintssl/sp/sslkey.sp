# sslkey: private keys for SprintSSL: PEM / DER parsing (PKCS#8, PKCS#1 RSA, SEC1 EC) and signing with every TLS signature scheme the library speaks.
#
#   let k = sslkey.load(pem_text)              # {kind: "rsa" | "ecdsa" | "ed25519", ...}; throws error("EKEY", why)
#   sslkey.schemes(k, true)                    # the TLS SignatureScheme code points the key can sign with (TLS 1.3 when the flag is true, else TLS 1.2), best first
#   sslkey.sign(k, 0x0804, data)               # the signature bytes for that scheme (RSA-PSS needs the RNG, ECDSA uses RFC 6979)
#
# RSA keys sign through the constant-time CRT code in sslcore (checked against the public key before a result is released).
import sslcore
import sslasn1 as asn1
import sslx509 as x509

const OID_RSA = "1.2.840.113549.1.1.1"
const OID_EC = "1.2.840.10045.2.1"
const OID_P256 = "1.2.840.10045.3.1.7"
const OID_P384 = "1.3.132.0.34"
const OID_P521 = "1.3.132.0.35"
const OID_ED25519 = "1.3.101.112"

# DigestInfo prefixes for PKCS#1 v1.5 signatures
const DI = {
    1: "3021300906052b0e03021a05000414",
    256: "3031300d060960864801650304020105000420",
    384: "3041300d060960864801650304020205000430",
    512: "3051300d060960864801650304020305000440"
}

func fail(msg):
    throw error("EKEY", msg)

# the first PEM block of a text whose label is one of ours: [label, DER]; nil when there is none
func pem_block(text):
    let pos = 0
    while true:
        let a = text.find("-----BEGIN ", pos)
        if a < 0:
            return nil
        let la = a + 11
        let lb = text.find("-----", la)
        if lb < 0:
            return nil
        let label = text.slice(la, lb)
        let tail = "-----END " .. label .. "-----"
        let e = text.find(tail, lb)
        if e < 0:
            return nil
        if label == "PRIVATE KEY" or label == "RSA PRIVATE KEY" or label == "EC PRIVATE KEY":
            return [label, x509.b64decode(text.slice(lb + 5, e))]
        if label == "ENCRYPTED PRIVATE KEY" or text.slice(lb + 5, e).find("Proc-Type", 0) >= 0:
            fail("encrypted private keys are not supported (decrypt the key first)")
        pos = e + len(tail)

func rsa_from(der, node):
    let p = asn1.children(der, node)
    if len(p) < 9:
        fail("a truncated RSA private key")
    let k = {kind: "rsa", n: asn1.uint_bytes(der, p[1]), e: asn1.uint_bytes(der, p[2]), d: asn1.uint_bytes(der, p[3]), p: asn1.uint_bytes(der, p[4]), q: asn1.uint_bytes(der, p[5]),
             dp: asn1.uint_bytes(der, p[6]), dq: asn1.uint_bytes(der, p[7]), qi: asn1.uint_bytes(der, p[8])}
    let sum = len(k.p) + len(k.q) - len(k.n)
    if len(k.n) < 64 or sum < -1 or sum > 1:
        fail("this RSA key has an unusual shape (modulus " .. to_string(len(k.n) * 8) .. " bits)")
    return k

func pad_to(b, n):
    if len(b) > n:
        fail("a scalar is too long")
    let z = []
    for i in range(n - len(b)):
        z.append(0)
    return sslcore.concat([z, b])

func ec_from(der, node, curve_oid):
    let p = asn1.children(der, node)
    if len(p) < 2:
        fail("a truncated EC private key")
    let priv = asn1.content(der, p[1])
    for c in p:
        if c.cls == 2 and c.tag == 0:
            curve_oid = asn1.oid(der, asn1.children(der, c)[0]) if len(asn1.children(der, c)) > 0 else curve_oid
    if curve_oid == OID_P256:
        return {kind: "ecdsa", curve: 256, priv: pad_to(priv, 32)}
    if curve_oid == OID_P384:
        return {kind: "ecdsa", curve: 384, priv: pad_to(priv, 48)}
    if curve_oid == OID_P521:
        return {kind: "ecdsa", curve: 521, priv: pad_to(priv, 66)}
    fail("unsupported EC curve " .. to_string(curve_oid))

# a private key from PEM text (str) or DER bytes
export func load(src):
    let der = src
    let label = nil
    if type(src) == "string":
        let blk = pem_block(src)
        if blk == nil:
            fail("no private key found")
        label = blk[0]
        der = blk[1]
    let top = asn1.read(der, 0)
    if top.tag != 16:
        fail("not a private key")
    if label == "RSA PRIVATE KEY":
        return rsa_from(der, top)
    if label == "EC PRIVATE KEY":
        return ec_from(der, top, nil)
    let ch = asn1.children(der, top)
    if len(ch) >= 3 and ch[0].tag == 2 and ch[1].tag == 16 and ch[2].tag == 4:         # PKCS#8
        let alg = asn1.children(der, ch[1])
        let oid = asn1.oid(der, alg[0])
        let inner = asn1.content(der, ch[2])
        if oid == OID_RSA:
            return rsa_from(inner, asn1.read(inner, 0))
        if oid == OID_EC:
            let curve = asn1.oid(der, alg[1]) if len(alg) > 1 else nil
            return ec_from(inner, asn1.read(inner, 0), curve)
        if oid == OID_ED25519:
            let s = asn1.read(inner, 0)
            if s.tag != 4 or s.e - s.s != 32:
                fail("a malformed Ed25519 private key")
            return {kind: "ed25519", seed: asn1.content(inner, s)}
        fail("unsupported private key algorithm " .. oid)
    if len(ch) >= 9 and ch[0].tag == 2:
        return rsa_from(der, top)                  # a bare PKCS#1 key
    if len(ch) >= 2 and ch[0].tag == 2 and ch[1].tag == 4:
        return ec_from(der, top, nil)              # a bare SEC1 key
    fail("an unrecognised private key format")

# the signature a TLS 1.0/1.1 ServerKeyExchange carries: RSA over MD5 || SHA-1 (pseudo scheme 0xff01), ECDSA over SHA-1 (0x0203)
export func legacy_scheme(k):
    if k.kind == "ecdsa":
        return 0x0203
    if k.kind == "rsa":
        return 0xff01
    return nil

# the TLS signature schemes this key can sign with, best first
export func schemes(k, v13):
    if k.kind == "ed25519":
        return [0x0807]
    if k.kind == "ecdsa":
        if v13:
            return [0x0403] if k.curve == 256 else ([0x0503] if k.curve == 384 else [0x0603])
        if k.curve == 521:
            return [0x0603, 0x0503, 0x0403]
        return [0x0403, 0x0503, 0x0603] if k.curve == 256 else [0x0503, 0x0403, 0x0603]
    if v13:
        return [0x0804, 0x0805, 0x0806]
    return [0x0804, 0x0805, 0x0806, 0x0401, 0x0501, 0x0601]

func der_int(b):
    let i = 0
    while i < len(b) - 1 and b[i] == 0:
        i += 1
    let v = b.slice(i)
    if v[0] >= 128:
        v = sslcore.concat([[0], v])
    return asn1.enc(2, v)

export func ecdsa_der(rs):
    let n = len(rs) // 2
    return asn1.enc(0x30, sslcore.concat([der_int(rs.slice(0, n)), der_int(rs.slice(n))]))

func bit_length(n):
    let i = 0
    while i < len(n) - 1 and n[i] == 0:
        i += 1
    let top = n[i]
    let b = 0
    while top > 0:
        b += 1
        top = top >> 1
    return (len(n) - i - 1) * 8 + b

func hash_of(scheme):
    if scheme == 0x0203:
        return 1
    if scheme == 0x0804 or scheme == 0x0401 or scheme == 0x0403:
        return 256
    if scheme == 0x0805 or scheme == 0x0501 or scheme == 0x0503:
        return 384
    return 512

func rsa_raw(k, em):
    let s = sslcore.rsa_private(k.n, k.e, k.p, k.q, k.dp, k.dq, k.qi, em)
    if s == nil:
        fail("the RSA private operation failed")
    return s

# a signature over data for a TLS scheme; throws when the key cannot make it
export func sign(k, scheme, data):
    if k.kind == "ed25519":
        if scheme != 0x0807:
            fail("an Ed25519 key signs with ed25519 only")
        return sslcore.ed25519_sign(k.seed, data)
    if k.kind == "ecdsa":
        let h = hash_of(scheme)
        if scheme != 0x0403 and scheme != 0x0503 and scheme != 0x0603 and scheme != 0x0203:
            fail("an ECDSA key cannot sign with this scheme")
        let rs = sslcore.ecdsa_sign(k.curve, k.priv, sslcore.hash(h, data))
        if rs == nil:
            fail("ECDSA signing failed")
        return ecdsa_der(rs)
    let h = hash_of(scheme)
    let klen = len(k.n)
    if scheme == 0xff01:
        # TLS 1.0/1.1 (RFC 4346 7.4.3): PKCS#1 v1.5 over MD5(data) || SHA1(data) with no DigestInfo
        let t = sslcore.concat([sslcore.hash(5, data), sslcore.hash(1, data)])
        let ff = []
        for i in range(klen - len(t) - 3):
            ff.append(255)
        return rsa_raw(k, sslcore.concat([[0, 1], ff, [0], t]))
    if scheme == 0x0804 or scheme == 0x0805 or scheme == 0x0806:
        # EMSA-PSS (RFC 8017 9.1.1), salt as long as the hash
        let mhash = sslcore.hash(h, data)
        let hl = len(mhash)
        let modbits = bit_length(k.n)
        let emlen = (modbits - 1 + 7) // 8
        if emlen < 2 * hl + 2:
            fail("the RSA key is too small for this hash")
        let salt = sslcore.random(hl)
        let hh = sslcore.hash(h, sslcore.concat([[0, 0, 0, 0, 0, 0, 0, 0], mhash, salt]))
        let ps = []
        for i in range(emlen - 2 * hl - 2):
            ps.append(0)
        let db = sslcore.concat([ps, [1], salt])
        let mask = x509.mgf1(h, hh, len(db))
        let masked = x509.xor_bytes(db, mask)
        let topbits = 8 * emlen - (modbits - 1)
        masked[0] = masked[0] & (255 >> topbits)
        let em = sslcore.concat([masked, hh, [0xbc]])
        return rsa_raw(k, pad_to(em, klen))
    if scheme == 0x0401 or scheme == 0x0501 or scheme == 0x0601:
        let t = sslcore.concat([sslcore.unhex(DI[h]), sslcore.hash(h, data)])
        if klen < len(t) + 11:
            fail("the RSA key is too small for this hash")
        let ff = []
        for i in range(klen - len(t) - 3):
            ff.append(255)
        return rsa_raw(k, sslcore.concat([[0, 1], ff, [0], t]))
    fail("an RSA key cannot sign with this scheme")
