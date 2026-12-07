# sslocsp: checking a stapled OCSP response (RFC 6960) for a certificate
#
#   sslocsp.check(resp_der, leaf, issuer, now)    # nil when the response says "good" for this certificate and is signed and fresh; else the reason (str)
#
# The response must be signed by the issuer, or by a responder certificate the issuer signed that carries the OCSPSigning extended key usage.
# The CertID may be hashed with SHA-1 (what most responders use), SHA-256, SHA-384 or SHA-512; SHA-1 is only used to match names, never to authenticate anything.
import sslcore
import sslasn1 as asn1
import sslx509 as x509

const OID_SHA1 = "1.3.14.3.2.26"
const OID_SHA256 = "2.16.840.1.101.3.4.2.1"
const OID_SHA384 = "2.16.840.1.101.3.4.2.2"
const OID_SHA512 = "2.16.840.1.101.3.4.2.3"
const OID_BASIC = "1.3.6.1.5.5.7.48.1.1"
const OID_OCSP_SIGNING = "1.3.6.1.5.5.7.3.9"
const SLACK = 300                                  # seconds of clock difference tolerated

func rol(x, n):
    return ((x << n) | (x >> (32 - n))) & 0xffffffff

export func sha1(data):
    let h0 = 0x67452301
    let h1 = 0xefcdab89
    let h2 = 0x98badcfe
    let h3 = 0x10325476
    let h4 = 0xc3d2e1f0
    let msg = []
    for b in data:
        msg.append(b)
    let n = len(msg)
    msg.append(0x80)
    while len(msg) % 64 != 56:
        msg.append(0)
    let bits = n * 8
    for i in range(8):
        msg.append((bits >> (56 - 8 * i)) & 255)
    for blk in range(0, len(msg), 64):
        let w = []
        for i in range(16):
            let o = blk + 4 * i
            w.append((msg[o] << 24) | (msg[o + 1] << 16) | (msg[o + 2] << 8) | msg[o + 3])
        for i in range(16, 80):
            w.append(rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1))
        let a = h0
        let b = h1
        let c = h2
        let d = h3
        let e = h4
        for i in range(80):
            let f = 0
            let k = 0
            if i < 20:
                f = (b & c) | ((~b & 0xffffffff) & d)
                k = 0x5a827999
            elif i < 40:
                f = b ^ c ^ d
                k = 0x6ed9eba1
            elif i < 60:
                f = (b & c) | (b & d) | (c & d)
                k = 0x8f1bbcdc
            else:
                f = b ^ c ^ d
                k = 0xca62c1d6
            let t = (rol(a, 5) + f + e + k + w[i]) & 0xffffffff
            e = d
            d = c
            c = rol(b, 30)
            b = a
            a = t
        h0 = (h0 + a) & 0xffffffff
        h1 = (h1 + b) & 0xffffffff
        h2 = (h2 + c) & 0xffffffff
        h3 = (h3 + d) & 0xffffffff
        h4 = (h4 + e) & 0xffffffff
    let out = []
    for h in [h0, h1, h2, h3, h4]:
        out.extend([(h >> 24) & 255, (h >> 16) & 255, (h >> 8) & 255, h & 255])
    return sslcore.concat([out])

func hash_by_oid(oid, data):
    if oid == OID_SHA1:
        return sha1(data)
    if oid == OID_SHA256:
        return sslcore.hash(256, data)
    if oid == OID_SHA384:
        return sslcore.hash(384, data)
    if oid == OID_SHA512:
        return sslcore.hash(512, data)
    return nil

func has_eku(c, oid):
    if c.eku == nil:
        return false
    for e in c.eku:
        if e == oid:
            return true
    return false

# the signature on tbs by a certificate's key, for the response's AlgorithmIdentifier
func sig_ok(c, alg_oid, alg_params, tbs, sig):
    let fake = {sig_oid: alg_oid, sig_params: alg_params, tbs: tbs, sig: sig}
    return x509.signed_by(fake, c)

# returns nil when the response is a valid "good" for leaf, else a reason
export func check(resp, leaf, issuer, now):
    try:
        return check_(resp, leaf, issuer, now)
    catch e:
        return "unreadable OCSP response"

func check_(der, leaf, issuer, now):
    let top = asn1.read(der, 0)
    let parts = asn1.children(der, top)
    if len(parts) < 1 or parts[0].tag != 10:
        return "unreadable OCSP response"
    if der[parts[0].s] != 0:
        return "the OCSP responder reported an error (status " .. to_string(der[parts[0].s]) .. ")"
    if len(parts) < 2:
        return "an OCSP response without a body"
    let rb = asn1.children(der, asn1.children(der, parts[1])[0])
    if asn1.oid(der, rb[0]) != OID_BASIC:
        return "an unsupported OCSP response type"
    let inner = asn1.content(der, rb[1])
    let basic = asn1.read(inner, 0)
    let bp = asn1.children(inner, basic)
    if len(bp) < 3:
        return "a truncated OCSP response"
    let tbs = bp[0]
    let alg = asn1.children(inner, bp[1])
    let alg_oid = asn1.oid(inner, alg[0])
    let alg_params = asn1.raw(inner, alg[1]) if len(alg) > 1 else nil
    let sig = asn1.bits(inner, bp[2])
    let tbs_raw = asn1.raw(inner, tbs)
    # who signed
    let signer = issuer
    for p in bp.slice(3):
        if p.cls == 2 and p.tag == 0:
            for cd in asn1.children(inner, asn1.children(inner, p)[0]):
                let rc = x509.parse(asn1.raw(inner, cd))
                if x509.same_bytes(rc.der, issuer.der):
                    continue
                if x509.signed_by(rc, issuer) and has_eku(rc, OID_OCSP_SIGNING):
                    if now != nil and (now < rc.not_before or now > rc.not_after):
                        return "the OCSP responder certificate is not valid now"
                    signer = rc
                    break
    if not sig_ok(signer, alg_oid, alg_params, tbs_raw, sig):
        return "the OCSP response signature is wrong"
    # ResponseData
    let rd = asn1.children(inner, tbs)
    let i = 0
    if rd[0].cls == 2 and rd[0].tag == 0:
        i = 1
    let rid = rd[i]                          # responderID: [1] name or [2] key hash
    if rid.cls == 2 and rid.tag == 1:
        if not x509.same_bytes(asn1.raw(inner, asn1.children(inner, rid)[0]), signer.subject):
            return "the OCSP response is from a different responder than its signer"
    let singles = asn1.children(inner, rd[i + 2])
    for sr in singles:
        let f = asn1.children(inner, sr)
        let cid = asn1.children(inner, f[0])
        let hoid = asn1.oid(inner, asn1.children(inner, cid[0])[0])
        let nh = hash_by_oid(hoid, leaf.issuer)
        if nh == nil:
            continue
        let kh = hash_by_oid(hoid, issuer.key)
        if not sslcore.eq(asn1.content(inner, cid[1]), nh) or not sslcore.eq(asn1.content(inner, cid[2]), kh):
            continue
        if not sslcore.eq(asn1.uint_bytes(inner, cid[3]), leaf.serial):
            continue
        # this is our certificate
        let st = f[1]
        if st.cls == 2 and st.tag == 1:
            return "the certificate has been revoked"
        if not (st.cls == 2 and st.tag == 0):
            return "the certificate's revocation status is unknown"
        let this_update = asn1.time(inner, f[2])
        if now != nil and this_update > now + SLACK:
            return "the OCSP response is from the future"
        if len(f) > 3 and f[3].cls == 2 and f[3].tag == 0:
            let next_update = asn1.time(inner, asn1.children(inner, f[3])[0])
            if now != nil and next_update < now - SLACK:
                return "the OCSP response has expired"
        elif now != nil and now - this_update > 7 * 86400:
            return "the OCSP response is too old"
        return nil
    return "the OCSP response does not cover this certificate"
