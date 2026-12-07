# Encrypted Client Hello (RFC 9849 / draft-ietf-tls-esni): HPKE (RFC 9180) with DHKEM(X25519, HKDF-SHA256), HKDF-SHA256 and AES-128-GCM or ChaCha20-Poly1305,
# and the ECHConfig / ECHConfigList structures. ssltls uses it for both ends of the handshake.
import sslcore

export const KEM_X25519 = 0x0020
export const KDF_SHA256 = 0x0001
export const AEAD_AES128 = 0x0001
export const AEAD_CHACHA = 0x0003
const VERSION = 0xfe0d

func fail(msg):
    throw error("EECH", msg)

func u16(v):
    return [(v >> 8) & 255, v & 255]

func i2osp(v, n):
    let out = []
    for i in range(n):
        out.append((v >> (8 * (n - 1 - i))) & 255)
    return out

func cat(parts):
    return sslcore.concat(parts)

func str(s):
    return sslcore.from_str(s)

func suite_kem():
    return cat([str("KEM"), u16(KEM_X25519)])

func suite_hpke(kdf, aead):
    return cat([str("HPKE"), u16(KEM_X25519), u16(kdf), u16(aead)])

func lextract(suite, salt, label, ikm):
    return sslcore.hkdf_extract(256, salt, cat([str("HPKE-v1"), suite, str(label), ikm]))

func lexpand(suite, prk, label, info, n):
    return sslcore.hkdf_expand(256, prk, cat([u16(n), str("HPKE-v1"), suite, str(label), info]), n)

func extract_and_expand(dh, kem_context):
    let ks = suite_kem()
    let eae = lextract(ks, [], "eae_prk", dh)
    return lexpand(ks, eae, "shared_secret", kem_context, 32)

# the AEAD context of RFC 9180 5.1 for base mode: {key, nonce, seq, aead}
func key_schedule(shared, info, kdf, aead):
    let s = suite_hpke(kdf, aead)
    let psk_id_hash = lextract(s, [], "psk_id_hash", [])
    let info_hash = lextract(s, [], "info_hash", info)
    let ctx = cat([[0], psk_id_hash, info_hash])
    let secret = lextract(s, shared, "secret", [])
    let nk = 16 if aead == AEAD_AES128 else 32
    return {key: lexpand(s, secret, "key", ctx, nk), nonce: lexpand(s, secret, "base_nonce", ctx, 12), seq: 0, aead: aead}

func nonce_for(c):
    let n = []
    let sq = i2osp(c.seq, 12)
    for i in range(12):
        n.append(c.nonce[i] ^ sq[i])
    return n

# SetupBaseS: [enc, context]; sk_e only for tests
export func setup_sender(pk, info, kdf, aead, sk_e = nil):
    if kdf != KDF_SHA256 or (aead != AEAD_AES128 and aead != AEAD_CHACHA):
        fail("unsupported HPKE suite")
    let sk = sk_e if sk_e != nil else sslcore.random(32)
    let enc = sslcore.x25519_base(sk)
    let dh = sslcore.x25519(sk, pk)
    if dh == nil:
        fail("bad HPKE public key")
    let shared = extract_and_expand(dh, cat([enc, pk]))
    return [enc, key_schedule(shared, info, kdf, aead)]

export func setup_receiver(enc, sk, info, kdf, aead):
    if kdf != KDF_SHA256 or (aead != AEAD_AES128 and aead != AEAD_CHACHA) or len(enc) != 32:
        fail("unsupported HPKE suite")
    let dh = sslcore.x25519(sk, enc)
    if dh == nil:
        fail("bad HPKE encapsulated key")
    let pk = sslcore.x25519_base(sk)
    let shared = extract_and_expand(dh, cat([enc, pk]))
    return key_schedule(shared, info, kdf, aead)

export func seal(c, aad, pt):
    let n = nonce_for(c)
    c.seq += 1
    if c.aead == AEAD_AES128:
        return sslcore.gcm_seal(c.key, n, aad, pt)
    return sslcore.chacha_seal(c.key, n, aad, pt)

export func open(c, aad, ct):
    let n = nonce_for(c)
    c.seq += 1
    if c.aead == AEAD_AES128:
        return sslcore.gcm_open(c.key, n, aad, ct)
    return sslcore.chacha_open(c.key, n, aad, ct)

# ---- ECHConfig ----
# an ECHConfigList (u16 length, ECHConfigs) -> [{config (full bytes), id, kem, pk, suites [[kdf, aead]], max_name, public_name, ext}] for version 0xfe0d configs
export func parse_list(b):
    if len(b) < 2 or (b[0] << 8 | b[1]) + 2 != len(b):
        fail("bad ECHConfigList")
    let o = 2
    let out = []
    while o < len(b):
        if o + 4 > len(b):
            fail("bad ECHConfig")
        let ver = (b[o] << 8) | b[o + 1]
        let l = (b[o + 2] << 8) | b[o + 3]
        if o + 4 + l > len(b):
            fail("bad ECHConfig length")
        if ver == VERSION:
            let c = b.slice(o + 4, o + 4 + l)
            let p = 0
            let id = c[p]
            let kem = (c[p + 1] << 8) | c[p + 2]
            let pl = (c[p + 3] << 8) | c[p + 4]
            let pk = c.slice(p + 5, p + 5 + pl)
            p += 5 + pl
            let sl = (c[p] << 8) | c[p + 1]
            let suites = []
            for i in range(0, sl, 4):
                suites.append([(c[p + 2 + i] << 8) | c[p + 3 + i], (c[p + 4 + i] << 8) | c[p + 5 + i]])
            p += 2 + sl
            let maxn = c[p]
            let nl = c[p + 1]
            let name = sslcore.to_str(c.slice(p + 2, p + 2 + nl))
            p += 2 + nl
            out.append({config: b.slice(o, o + 4 + l), id: id, kem: kem, pk: pk, suites: suites, max_name: maxn, public_name: name})
        o += 4 + l
    return out

# build an ECHConfig for an X25519 public key
export func make_config(id, pk, public_name, max_name = 64, suites = nil):
    let ss = suites if suites != nil else [[KDF_SHA256, AEAD_AES128], [KDF_SHA256, AEAD_CHACHA]]
    let sb = []
    for s in ss:
        sb.append(u16(s[0]))
        sb.append(u16(s[1]))
    let sbc = cat(sb)
    let pn = str(public_name)
    let body = cat([[id], u16(KEM_X25519), u16(len(pk)), pk, u16(len(sbc)), sbc, [max_name, len(pn)], pn, u16(0)])
    return cat([u16(VERSION), u16(len(body)), body])

export func make_list(configs):
    let c = cat(configs)
    return cat([u16(len(c)), c])

# the info string of RFC 9849 6.1
export func info_for(config):
    return cat([str("tls ech"), [0], config])
