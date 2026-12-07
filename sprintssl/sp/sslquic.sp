# sslquic: QUIC (RFC 9000 / 9001) building blocks for HTTP/3. This first part is the packet layer: variable-length integers, Initial secrets, AEAD packet protection and header protection.
#
#   let k = sslquic.initial_keys(dcid)                           # {client: {key, iv, hp}, server: {...}}  (QUIC v1 Initial packets)
#   let pkt = sslquic.protect(keys, hp_kind, pn, header, payload)   # header = first byte .. packet number (pn length in the low two bits of byte 0), returns the wire packet
#   let r = sslquic.unprotect(keys, hp_kind, packet, pn_offset, largest)   # {pn, header, payload, pn_len} or nil when the packet does not authenticate
import sslcore

const INITIAL_SALT_V1 = "38762cf7f55934b34d179ae6a4c80cadccbb7f0a"

export func varint(v):
    if v < 64:
        return [v]
    if v < 16384:
        return [64 | (v >> 8), v & 255]
    if v < 1073741824:
        return [128 | (v >> 24), (v >> 16) & 255, (v >> 8) & 255, v & 255]
    return [192 | ((v >> 56) & 63), (v >> 48) & 255, (v >> 40) & 255, (v >> 32) & 255, (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255]

# [value, bytes used] from b at o; nil when truncated
export func read_varint(b, o):
    if o >= len(b):
        return nil
    let n = 1 << (b[o] >> 6)
    if o + n > len(b):
        return nil
    let v = b[o] & 63
    for i in range(1, n):
        v = (v << 8) | b[o + i]
    return [v, n]

func label(prefix_len, name, length):
    let full = sslcore.from_str("tls13 " .. name)
    return sslcore.concat([[(length >> 8) & 255, length & 255, len(full)], full, [0]])

func expand(h, secret, name, length):
    return sslcore.hkdf_expand(h, secret, label(0, name, length), length)

# the packet-protection keys of one direction from its traffic secret (hash 256 / 384) and AEAD key length
export func keys_from_secret(h, secret, key_len):
    return {key: expand(h, secret, "quic key", key_len), iv: expand(h, secret, "quic iv", 12), hp: expand(h, secret, "quic hp", key_len), secret: secret, h: h}

export func initial_keys(dcid):
    let init = sslcore.hkdf_extract(256, sslcore.unhex(INITIAL_SALT_V1), dcid)
    return {client: keys_from_secret(256, expand(256, init, "client in", 32), 16), server: keys_from_secret(256, expand(256, init, "server in", 32), 16)}

# the next generation of 1-RTT keys (key update, RFC 9001 6)
export func next_keys(k):
    return keys_from_secret(k.h, expand(k.h, k.secret, "quic ku", len(k.secret)), len(k.key))

func nonce_for(k, pn):
    let n = []
    for i in range(12):
        n.append(k.iv[i])
    for i in range(8):
        n[11 - i] = n[11 - i] ^ ((pn >> (8 * i)) & 255)
    return sslcore.concat([n])

# hp_kind: "aes" (AES-128/256-GCM suites) or "chacha"
func hp_mask(k, hp_kind, sample):
    if hp_kind == "chacha":
        return sslcore.chacha_hp(k.hp, sample)
    return sslcore.aes_block(k.hp, sample)

func seal(k, hp_kind, nonce, aad, payload):
    if hp_kind == "chacha":
        return sslcore.chacha_seal(k.key, nonce, aad, payload)
    return sslcore.gcm_seal(k.key, nonce, aad, payload)

func open_(k, hp_kind, nonce, aad, ct):
    if hp_kind == "chacha":
        return sslcore.chacha_open(k.key, nonce, aad, ct)
    return sslcore.gcm_open(k.key, nonce, aad, ct)

# a protected packet from header (its last 1..4 bytes are the truncated packet number) and the frames payload; the payload is padded so the header-protection sample exists
export func protect(k, hp_kind, pn, header, payload):
    let pn_len = (header[0] & 3) + 1
    let body = payload
    let need = 4 - pn_len                                         # the sample starts 4 bytes after the packet number field and is 16 bytes: payload + tag >= 4 - pn_len + 16
    let pad = []
    if len(payload) + 16 < need + 16:
        for i in range(need - len(payload)):
            pad.append(0)
        body = sslcore.concat([payload, pad])
    let ct = seal(k, hp_kind, nonce_for(k, pn), header, body)
    let sample = ct.slice(need, need + 16)
    let mask = hp_mask(k, hp_kind, sample)
    let h = []
    for x in header:
        h.append(x)
    h[0] = h[0] ^ (mask[0] & (15 if (header[0] & 128) != 0 else 31))
    let po = len(header) - pn_len
    for i in range(pn_len):
        h[po + i] = h[po + i] ^ mask[1 + i]
    return sslcore.concat([h, ct])

# remove header protection and decrypt; pn_offset is where the packet number starts; largest the largest packet number received so far (-1 for none)
export func unprotect(k, hp_kind, pkt, pn_offset, largest):
    if len(pkt) < pn_offset + 4 + 16:
        return nil
    let sample = pkt.slice(pn_offset + 4, pn_offset + 20)
    let mask = hp_mask(k, hp_kind, sample)
    let first = pkt[0] ^ (mask[0] & (15 if (pkt[0] & 128) != 0 else 31))
    let pn_len = (first & 3) + 1
    let trunc = 0
    let hdr = []
    for i in range(pn_offset):
        hdr.append(pkt[i])
    hdr[0] = first
    for i in range(pn_len):
        let b = pkt[pn_offset + i] ^ mask[1 + i]
        hdr.append(b)
        trunc = (trunc << 8) | b
    let pn = decode_pn(largest, trunc, pn_len * 8)
    let aad = sslcore.concat([hdr])
    let pt = open_(k, hp_kind, nonce_for(k, pn), aad, pkt.slice(pn_offset + pn_len))
    if pt == nil:
        return nil
    return {pn: pn, header: aad, payload: pt, pn_len: pn_len}

# RFC 9000 appendix A.3
export func decode_pn(largest, truncated, bits):
    let expected = largest + 1
    let win = 1 << bits
    let hwin = win // 2
    let mask = win - 1
    let cand = (expected & ~mask) | truncated
    if cand <= expected - hwin and cand < (1 << 62) - win:
        return cand + win
    if cand > expected + hwin and cand >= win:
        return cand - win
    return cand
