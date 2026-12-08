# ssltls: TLS 1.3 (RFC 8446) for SprintSSL: the client, and a small server (used by the tests and for serving over SprintOS).
#
#   let c = ssltls.Conn("client", transport)        # transport: send(bytes) and recv(max, ms): bytes, nil on timeout, an empty value at the end of the stream
#   c.server_name = "example.com"; c.roots = [...parsed certificates]; c.now = unix seconds (nil: dates are not checked)
#   c.handshake()                                   # throws error("ETLS", reason) on any failure
#   c.write(sslcore.from_str("GET / HTTP/1.1\r\n..."))
#   let part = c.read(4096, 5000)                   # bytes; empty at the end (close_notify); nil on timeout
#   c.close()
#
# TLS 1.2 (client): ECDHE-ECDSA / ECDHE-RSA with AES-GCM or ChaCha20-Poly1305, extended master secret required, no renegotiation, downgrade sentinel checked.
# Cipher suites: TLS_AES_128_GCM_SHA256, TLS_AES_256_GCM_SHA384, TLS_CHACHA20_POLY1305_SHA256. Key exchange: X25519 (no HelloRetryRequest). Certificates:
# RSA (PKCS#1 v1.5 chains, RSA-PSS handshake signatures), ECDSA P-256 / P-384, Ed25519. Not done: session resumption / 0-RTT, client certificates (an empty
# Certificate is sent when asked), TLS 1.2, post-handshake authentication.
import sslcore
import sslx509 as x509
import sslocsp
import sslkey
import sslech

const SUITES = {
    4865: {name: "TLS_AES_128_GCM_SHA256", hash: 256, klen: 16, aead: "gcm"},
    4866: {name: "TLS_AES_256_GCM_SHA384", hash: 384, klen: 32, aead: "gcm"},
    4867: {name: "TLS_CHACHA20_POLY1305_SHA256", hash: 256, klen: 32, aead: "chacha"},
    # TLS 1.2: ECDHE key exchange with an AEAD only (no CBC, no RC4, no static RSA key exchange); the certificate key kind is "ec" (ECDSA / Ed25519) or "rsa"
    0xc02b: {name: "TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256", hash: 256, klen: 16, aead: "gcm", v12: true, kx: "ec"},
    0xc02c: {name: "TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384", hash: 384, klen: 32, aead: "gcm", v12: true, kx: "ec"},
    0xc02f: {name: "TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256", hash: 256, klen: 16, aead: "gcm", v12: true, kx: "rsa"},
    0xc030: {name: "TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384", hash: 384, klen: 32, aead: "gcm", v12: true, kx: "rsa"},
    0xcca9: {name: "TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256", hash: 256, klen: 32, aead: "chacha", v12: true, kx: "ec"},
    0xcca8: {name: "TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256", hash: 256, klen: 32, aead: "chacha", v12: true, kx: "rsa"},
    # opt-in legacy: AES-CBC with HMAC-SHA1 (TLS 1.0 to 1.2). They are in neither default list; add them to offer / server_suites.
    0xc009: {name: "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA", hash: 256, klen: 16, aead: "cbc", v12: true, kx: "ec"},
    0xc00a: {name: "TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA", hash: 256, klen: 32, aead: "cbc", v12: true, kx: "ec"},
    0xc013: {name: "TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA", hash: 256, klen: 16, aead: "cbc", v12: true, kx: "rsa"},
    0xc014: {name: "TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA", hash: 256, klen: 32, aead: "cbc", v12: true, kx: "rsa"}
}
const EMPTY = sslcore.concat([[]])      # shared empty byte buffer (never written to)
const H_SERVER_KEY_EXCHANGE = 12
const H_SERVER_HELLO_DONE = 14
const H_CLIENT_KEY_EXCHANGE = 16
const DOWNGRADE_12 = "444f574e47524401"
const DOWNGRADE_11 = "444f574e47524400"
const T_CCS = 20
const T_ALERT = 21
const T_HS = 22
const T_APP = 23
const H_CLIENT_HELLO = 1
const H_SERVER_HELLO = 2
const H_NEW_TICKET = 4
const H_ENC_EXT = 8
const H_CERT = 11
const H_COMP_CERT = 25
const H_CERT_REQ = 13
const H_CERT_VERIFY = 15
const H_FINISHED = 20
const H_KEY_UPDATE = 24
const HRR_RANDOM = "cf21ad74e59a6111be1d8c021e65b891c2a211167abb8c5e079e09e2c8a8339c"

func qyield():
    yield nil

func curve_of(group):
    return 256 if group == 23 else (384 if group == 24 else 521)

func fail(msg):
    throw error("ETLS", msg)

func u16(v):
    return [(v >> 8) & 255, v & 255]

func u24(v):
    return [(v >> 16) & 255, (v >> 8) & 255, v & 255]

func vec8(b):
    return sslcore.concat([[len(b)], b])

func vec16(b):
    return sslcore.concat([u16(len(b)), b])

func vec24(b):
    return sslcore.concat([u24(len(b)), b])

func rd16(b, o):
    return (b[o] << 8) | b[o + 1]

func rd24(b, o):
    return (b[o] << 16) | (b[o + 1] << 8) | b[o + 2]

func ext(type, body):
    return sslcore.concat([u16(type), vec16(body)])

func hs_msg(type, body):
    return sslcore.concat([[type], vec24(body)])

# HKDF-Expand-Label (RFC 8446 7.1)
func expand_label(h, secret, label, ctx, n):
    let lb = sslcore.from_str("tls13 " .. label)
    let info = sslcore.concat([u16(n), vec8(lb), vec8(ctx)])
    return sslcore.hkdf_expand(h, secret, info, n)

# TLS 1.2 PRF (RFC 5246 5): P_hash(secret, label + seed)
func prf(h, secret, label, seed, n):
    let ls = sslcore.concat([sslcore.from_str(label), seed])
    if h == 0:
        # TLS 1.0/1.1 (RFC 2246 5): P_MD5 over the first half of the secret XOR P_SHA-1 over the second half (they share the middle byte when the length is odd)
        let half = (len(secret) + 1) // 2
        return x509.xor_bytes(p_hash(5, secret.slice(0, half), ls, n), p_hash(1, secret.slice(len(secret) - half), ls, n))
    return p_hash(h, secret, ls, n)

func p_hash(h, secret, ls, n):
    let chunks = []
    let a = ls
    let total = 0
    while total < n:
        a = sslcore.hmac(h, secret, a)
        let chunk = sslcore.hmac(h, secret, sslcore.concat([a, ls]))
        chunks.append(chunk)
        total += len(chunk)
    return sslcore.concat(chunks).slice(0, n)

# DER of an ECDSA signature from r || s
func der_int(b):
    let i = 0
    while i < len(b) - 1 and b[i] == 0:
        i += 1
    let v = b.slice(i)
    if v[0] >= 128:
        v = sslcore.concat([[0], v])
    return sslcore.concat([[2], der_len(len(v)), v])

func der_len(n):
    if n < 128:
        return [n]
    return [129, n]

func ecdsa_der(rs):
    let q = len(rs) // 2
    let body = sslcore.concat([der_int(rs.slice(0, q)), der_int(rs.slice(q))])
    return sslcore.concat([[48], der_len(len(body)), body])

func u32(v):
    return [(v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255]

func seq8(seq):
    let o = []
    for i in range(8):
        o.append((seq >> (56 - 8 * i)) & 255)
    return o

func u32v(b):
    return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]

# a ClientHello body, parsed
func parse_ch(b):
    let ch = {ver: rd16(b, 0), random: b.slice(2, 34), sid: nil, suites: [], versions: [], groups: [], sigalgs: [], shares: [], alpn: [], sni: nil, ems: false, reneg: false, ec_formats: false,
              status_request: false, ticket_ext: false, ticket: nil, psk: false, psk_dhe: false, psk_ids: [], psk_binders: [], binders_off: 0, quic_tp: nil, cert_algs: [], early: false, ech: nil, ext_list: []}
    let o = 34
    ch.sid = b.slice(o + 1, o + 1 + b[o])
    o += 1 + b[o]
    let csl = rd16(b, o)
    for i in range(csl // 2):
        ch.suites.append(rd16(b, o + 2 + 2 * i))
    o += 2 + csl
    o += 1 + b[o]
    let end = o + 2 + rd16(b, o)
    o += 2
    if end > len(b):
        fail("bad ClientHello extensions")
    let seen = {}
    while o + 4 <= end:
        let t = rd16(b, o)
        let l = rd16(b, o + 2)
        if o + 4 + l > end:
            fail("bad ClientHello extension")
        if seen[t] != nil:
            fail("a repeated extension")
        seen[t] = true
        let v = b.slice(o + 4, o + 4 + l)
        ch.ext_list.append([t, b.slice(o, o + 4 + l)])
        if t == 0xfe0d and l >= 1:
            if v[0] == 0 and l >= 10:
                let el = rd16(v, 6)
                ch.ech = {type: 0, kdf: rd16(v, 1), aead: rd16(v, 3), id: v[5], enc: v.slice(8, 8 + el), poff: o + 4 + 8 + el + 2, payload: v.slice(10 + el, 10 + el + rd16(v, 8 + el))}
            elif v[0] == 1:
                ch.ech = {type: 1}
        if t == 0:
            if l >= 5 and v[2] == 0:
                ch.sni = sslcore.to_str(v.slice(5, 5 + rd16(v, 3)))
        elif t == 10:
            for i in range(2, l - 1, 2):
                ch.groups.append(rd16(v, i))
        elif t == 13:
            for i in range(2, l - 1, 2):
                ch.sigalgs.append(rd16(v, i))
        elif t == 43:
            for i in range(1, l - 1, 2):
                ch.versions.append(rd16(v, i))
        elif t == 51:
            let p = 2
            while p + 4 <= l:
                let kl = rd16(v, p + 2)
                ch.shares.append([rd16(v, p), v.slice(p + 4, p + 4 + kl)])
                p += 4 + kl
        elif t == 16:
            let p = 2
            while p < l:
                ch.alpn.append(sslcore.to_str(v.slice(p + 1, p + 1 + v[p])))
                p += 1 + v[p]
        elif t == 23:
            ch.ems = true
        elif t == 0xff01:
            ch.reneg = true
        elif t == 11:
            ch.ec_formats = true
        elif t == 5:
            ch.status_request = true
        elif t == 0x39:
            ch.quic_tp = v
        elif t == 42:
            ch.early = true
        elif t == 27:
            for i in range(1, l - 1, 2):
                ch.cert_algs.append(rd16(v, i))
        elif t == 35:
            ch.ticket_ext = true
            ch.ticket = v
        elif t == 45:
            for i in range(1, l):
                if v[i] == 1:
                    ch.psk_dhe = true
        elif t == 41:
            ch.psk = true
            let il = rd16(v, 0)
            let p = 2
            while p < 2 + il:
                let n = rd16(v, p)
                ch.psk_ids.append([v.slice(p + 2, p + 2 + n), u32v(v.slice(p + 2 + n, p + 6 + n))])
                p += 6 + n
            ch.binders_off = o + 4 + 2 + il
            let bl = rd16(v, 2 + il)
            p = 4 + il
            while p < 4 + il + bl:
                ch.psk_binders.append(v.slice(p + 1, p + 1 + v[p]))
                p += 1 + v[p]
            if o + 4 + l != end:
                fail("the pre_shared_key extension must come last")
        o += 4 + l
    if ch.suites.contains(0x00ff):
        ch.reneg = true
    return ch

# a traffic direction: key, iv, sequence number
class Dir:
    let key = nil
    let iv = nil
    let seq = 0
    let aead = "gcm"
    let on = false
    let pending = false          # TLS 1.2: keys are ready, switched on by the peer's ChangeCipherSpec
    let mac = nil                # AES-CBC suites: the HMAC-SHA1 key (iv then holds the chained IV of TLS 1.0, or nothing)

func xor_seq(iv, seq):
    let n = []
    for i in range(12):
        n.append(iv[i])
    for i in range(8):
        n[11 - i] = n[11 - i] ^ ((seq >> (8 * i)) & 255)
    return sslcore.concat([n])

export class Conn:
    let role = "client"
    let io = nil
    let server_name = nil
    let roots = nil
    let now = nil
    let verify = true
    let alpn = nil
    # cipher suites offered: TLS 1.3 (4865 4866 4867) and TLS 1.2 ECDHE + AEAD (0xc02b 0xc02f 0xcca9 0xcca8 0xc02c 0xc030). Offer only one family to pin the version.
    let offer = [4865, 4866, 4867, 0xc02b, 0xc02f, 0xcca9, 0xcca8, 0xc02c, 0xc030]
    let v12 = false              # the connection runs TLS 1.2 or older (see pver)
    let pver = 0x0304            # the protocol version in use (0x0301 TLS 1.0, 0x0302 TLS 1.1, 0x0303 TLS 1.2, 0x0304 TLS 1.3)
    let rminor = 3               # the minor version number records carry
    let min_version = 0x0303     # client: the oldest version to accept (0x0301 allows TLS 1.0/1.1; the CBC suites 0xc013 ... must be in offer)
    let require_ems = false      # TLS 1.2: refuse servers without extended master secret (RFC 7627)
    # client certificate: DER chain (leaf first) and the key {kind: "ed25519", seed} or {kind: "ecdsa", curve: 256 | 384, priv}
    let client_chain = nil
    let client_key = nil
    let session = nil            # a saved session from an earlier connection (see tickets) to resume with a PSK
    let tickets = nil            # sessions received on this connection (NewSessionTicket), newest last
    let resumed = false          # this handshake used the PSK
    let res_master = nil
    # server side
    let chain = nil              # the certificate chain to send (DER, leaf first)
    let ed_seed = nil            # the Ed25519 seed of the leaf key (or set server_key)
    let server_key = nil         # a key from sslkey.load, or {kind: "ed25519", seed} / {kind: "ecdsa", curve: 256 | 384, priv}
    let versions = [0x0304, 0x0303]                                  # protocol versions the server accepts
    let kx_group = nil                                               # the TLS 1.3 key exchange group that was used
    let pq = false                                                   # client: offer the X25519MLKEM768 hybrid (group 0x11ec) first
    let groups = [0x11ec, 29, 23, 24, 25]                                        # key exchange groups, preferred first
    let server_suites = [4865, 4866, 4867, 0xc02b, 0xc02c, 0xcca9, 0xc02f, 0xc030, 0xcca8]   # cipher suites, preferred first
    let client_auth = "none"     # "none", "request" (verify a certificate when one is sent) or "require"
    let client_roots = nil       # trusted roots for client certificates
    let ticket_key = nil         # 32 secret bytes: with them the server issues and accepts TLS 1.3 resumption tickets
    let ticket_lifetime = 86400
    let ticket_count = 1
    let on_sni = nil             # func(name) -> [chain, key] or nil: pick the certificate by server name
    let ocsp = nil               # client: nil (ignore), "check" (ask for a staple and reject a bad one) or "require" (also reject a missing one)
    let peer_staple = nil        # the OCSP response the server stapled, if any
    let ocsp_staple = nil        # a DER OCSP response to staple (sent when the client asks)
    # state
    let suite = nil
    let rd = nil
    let wr = nil
    let inbuf = nil
    let hsbuf = nil
    let transcript = nil
    let app = nil                # received application data not yet read
    let eof = false
    let secret_r = nil
    let secret_w = nil
    let peer_chain = nil
    let sent_alert = false
    let keylog = nil             # func(line): receives NSS key log lines (the format Wireshark reads) for every secret of the connection
    let exp_master = nil         # TLS 1.3 exporter master secret
    let master12 = nil           # TLS 1.2 master secret and the two randoms (for export_keying_material)
    let cr12 = nil
    let sr12 = nil
    let hs_done = false
    # QUIC (RFC 9001): when quic is set, handshake messages travel in CRYPTO frames of the QUIC connection instead of TLS records
    let cert_compress = false    # RFC 8879: offer / accept compressed certificate chains (TLS 1.3); the server sends brotli, zstd or zlib, in the client's order
    let cert_alg_used = 0        # the algorithm of the CompressedCertificate that was received (0: none)
    let cert_algs = [2, 3, 1]    # client: the algorithms to offer, preferred first (1 zlib, 2 brotli, 3 zstd: all three can be decompressed)
    let cert_was_compressed = false
    let fuzz_hook = nil          # tests only: function(handshake bytes) -> bytes, applied to every handshake record before it is protected
    let cert_send_algs = []      # server: the algorithms it will send, preferred first (empty: the client's order)
    # 0-RTT (RFC 8446 2.3). Client: set early_data (bytes) before handshake() when session is a ticket that allows it; early_accepted tells whether the server took it
    # (if not, send the data again). Server: set max_early_data > 0 and early_replay (a dict shared by all connections: the anti-replay store); the data arrives in early_received.
    # ECH (RFC 9849). Client: set ech_config_list (an ECHConfigList) before handshake(); ech_accepted tells the outcome, and when the server refuses, ech_retry holds its new configs.
    # Server: ech_keys = [{config: ECHConfig bytes, sk: 32-byte X25519 private key}]; ech_accepted is true when a ClientHelloInner was decrypted.
    let ech_config_list = nil
    let ech_keys = nil
    let ech_accepted = false
    let ech_retry = nil
    let ech_phase = nil
    let ech_public_name = nil
    let ech_outer_ext = nil
    let verify_name = nil
    let ech_rejected_offer = false
    let ech_state = nil
    let ech_hrr_ok = false
    let ech_orand = nil
    let ech_ctx = nil
    let ech_grease = false       # client without ech_config_list: send a random ECH extension so ECH use does not stand out
    let early_data = nil
    let early_accepted = false
    let early_offered = false
    let early_received = nil
    let max_early_data = 0
    let early_replay = nil
    let skip_early = false
    let quic_early = false       # QUIC client: offer 0-RTT when the session allows it (the QUIC layer sends the data itself)
    let early_secret = nil       # the client_early_traffic_secret of this handshake
    let early_ctx = nil          # QUIC server: bytes naming the transport parameters a ticket was issued under (0-RTT only resumes under the same ones)
    let skipped = 0
    let quic = nil               # object with on_keys(is_read, level, secret, suite), crypto_out(level, bytes) and pull(level) -> bytes or nil
    let quic_tp = nil            # our transport parameters (extension 0x39)
    let peer_tp = nil            # the peer's
    let rd_level = 0
    let wr_level = 0
    let last_alert = 0
    let negotiated_alpn = nil
    func init(self, role, io):
        self.role = role
        self.io = io
        self.rd = Dir()
        self.wr = Dir()
        self.inbuf = EMPTY
        self.hsbuf = sslcore.concat([[]])
        self.transcript = []
        self.tickets = []
        self.app = []

    # ---- records ----
    func send_plain(self, type, body):
        if self.quic != nil:
            return nil
        self.io.send(sslcore.concat([[type, 3, self.rminor], u16(len(body)), body]))

    # AES-CBC record (MAC then encrypt): TLS 1.1+ prefixes a random IV, TLS 1.0 chains the last ciphertext block and splits application data 1/n-1 against BEAST
    func send_cbc(self, type, body):
        if self.pver == 0x0301 and type == T_APP and len(body) > 1:
            self.send_cbc1(type, body.slice(0, 1))
            self.send_cbc1(type, body.slice(1))
            return nil
        self.send_cbc1(type, body)

    func send_cbc1(self, type, body):
        let seq = self.wr.seq
        self.wr.seq += 1
        let mac = sslcore.hmac(1, self.wr.mac, sslcore.concat([seq8(seq), [type, 3, self.rminor], u16(len(body)), body]))
        let data = sslcore.concat([body, mac])
        let padn = 16 - (len(data) % 16)
        let pad = []
        for i in range(padn):
            pad.append(padn - 1)
        let plain = sslcore.concat([data, pad])
        let payload = nil
        if self.pver == 0x0301:
            let ct = sslcore.cbc_seal(self.wr.key, self.wr.iv, plain)
            self.wr.iv = ct.slice(len(ct) - 16)
            payload = ct
        else:
            let iv = sslcore.random(16)
            payload = sslcore.concat([iv, sslcore.cbc_seal(self.wr.key, iv, plain)])
        self.io.send(sslcore.concat([[type, 3, self.rminor], u16(len(payload)), payload]))

    func send_record(self, type, body):
        if self.fuzz_hook != nil and type == T_HS:
            body = self.fuzz_hook(body)
        if self.quic != nil:
            if type == T_HS:
                self.quic.crypto_out(self.wr_level, body)
            return nil
        if not self.wr.on:
            self.send_plain(type, body)
            return nil
        if self.v12 and self.wr.aead == "cbc":
            self.send_cbc(type, body)
            return nil
        if self.v12:
            let seq = self.wr.seq
            self.wr.seq += 1
            let sb = seq8(seq)
            let aad = sslcore.concat([sb, [type, 3, 3], u16(len(body))])
            # the whole record (header, explicit nonce, ciphertext, tag) is made in one buffer: the seal takes the header as its prefix
            if self.wr.aead == "gcm":
                self.io.send(sslcore.gcm_seal(self.wr.key, sslcore.concat([self.wr.iv, sb]), aad, body, sslcore.concat([[type, 3, self.rminor], u16(len(body) + 24), sb])))
            else:
                self.io.send(sslcore.chacha_seal(self.wr.key, xor_seq(self.wr.iv, seq), aad, body, sslcore.concat([[type, 3, self.rminor], u16(len(body) + 16)])))
            return nil
        let inner = sslcore.concat([body, [type]])
        let n = len(inner) + 16
        let hdr = [23, 3, 3, (n >> 8) & 255, n & 255]
        let nonce = xor_seq(self.wr.iv, self.wr.seq)
        self.wr.seq += 1
        if self.wr.aead == "gcm":
            self.io.send(sslcore.gcm_seal(self.wr.key, nonce, hdr, inner, hdr))
        else:
            self.io.send(sslcore.chacha_seal(self.wr.key, nonce, hdr, inner, hdr))

    # take n bytes from the stream (waiting up to ms in total); nil on timeout
    func need(self, n, ms):
        while len(self.inbuf) < n:
            let part = self.io.recv(16384, ms)
            if part == nil:
                return false
            if len(part) == 0:
                fail("connection closed")
            self.inbuf = part if len(self.inbuf) == 0 else sslcore.concat([self.inbuf, part])
        return true

    # the next record: [type, bytes] with encryption removed; nil on timeout
    func read_record(self, ms):
        if not self.need(5, ms):
            return nil
        let ln = rd16(self.inbuf, 3)
        if ln > 16384 + 256:
            fail("record too long")
        if not self.need(5 + ln, 5000 if ms < 5000 else ms):
            fail("timed out inside a record")
        # the record stays where it lies in the input buffer (AEAD opens it there); only what follows it is copied out
        let buf = self.inbuf
        let type = buf[0]
        self.inbuf = EMPTY if len(buf) == 5 + ln else buf.slice(5 + ln)
        if type == T_CCS:
            if self.v12 and self.rd.pending:
                self.rd.on = true
                self.rd.pending = false
                self.rd.seq = 0
            return [T_CCS, buf.slice(5, 5 + ln)]
        if not self.rd.on:
            return [type, buf.slice(5, 5 + ln)]
        if self.v12:
            return self.open12(type, buf, ln)
        let hdr = buf.slice(0, 5)
        if type == T_ALERT and not self.hs_done:
            return [type, buf.slice(5, 5 + ln)]          # the peer can still be sending in the clear while it gives up on the handshake
        if type != T_APP:
            fail("unencrypted record after the handshake keys")
        let nonce = xor_seq(self.rd.iv, self.rd.seq)
        self.rd.seq += 1
        let pt = nil
        if self.rd.aead == "gcm":
            pt = sslcore.gcm_open(self.rd.key, nonce, hdr, buf, 5, ln)
        else:
            pt = sslcore.chacha_open(self.rd.key, nonce, hdr, buf, 5, ln)
        if pt == nil:
            if self.skip_early and self.skipped < 65536 + 16384:
                self.skipped += ln
                self.rd.seq -= 1
                return [T_CCS, []]                       # a 0-RTT record the server could not read (RFC 8446 4.2.10)
            fail("bad record MAC")
        let i = len(pt) - 1
        while i >= 0 and pt[i] == 0:
            i -= 1
        if i < 0:
            fail("empty inner plaintext")
        return [pt[i], pt.slice(0, i)]

    func open12(self, type, buf, ln):
        let seq = self.rd.seq
        self.rd.seq += 1
        let pt = nil
        if self.rd.aead == "cbc":
            let body = buf.slice(5, 5 + ln)
            let ex = self.pver != 0x0301
            let hdr = sslcore.concat([seq8(seq), [type, 3, self.rminor, 0, 0]])
            pt = sslcore.cbc_record_open(self.rd.key, self.rd.mac, self.rd.iv, hdr, 1 if ex else 0, body)
            if not ex and len(body) >= 16:
                self.rd.iv = body.slice(len(body) - 16)
        elif self.rd.aead == "gcm":
            if ln < 24:
                fail("short record")
            let aad = sslcore.concat([seq8(seq), [type, 3, 3], u16(ln - 24)])
            pt = sslcore.gcm_open(self.rd.key, sslcore.concat([self.rd.iv, buf.slice(5, 13)]), aad, buf, 13, ln - 8)
        else:
            if ln < 16:
                fail("short record")
            let aad = sslcore.concat([seq8(seq), [type, 3, 3], u16(ln - 16)])
            pt = sslcore.chacha_open(self.rd.key, xor_seq(self.rd.iv, seq), aad, buf, 5, ln)
        if pt == nil:
            fail("bad record MAC")
        return [type, pt]

    # RFC 8879: a CompressedCertificate body -> the Certificate message [type, body, raw] it stands for
    func decompress_cert(self, b):
        if len(b) < 8:
            fail("short CompressedCertificate")
        let alg = rd16(b, 0)
        let ulen = rd24(b, 2)
        let clen = rd24(b, 5)
        if not self.cert_algs.contains(alg) or len(b) != 8 + clen or ulen > 1048576:
            fail("bad CompressedCertificate")
        let body = nil
        if alg == 1:
            body = sslcore.inflate(b.slice(8), ulen)
        elif alg == 2:
            body = sslcore.brotli_decode(b.slice(8), ulen)
        else:
            body = sslcore.zstd_decode(b.slice(8), ulen)
        if body == nil or len(body) != ulen:
            fail("bad certificate compression data")
        self.cert_was_compressed = true
        self.cert_alg_used = alg
        return [H_CERT, body, nil]

    # ---- handshake message reading ----
    # the next whole handshake message [type, body, raw]
    func read_hs(self, ms):
        let junk = 0            # consecutive empty handshake records and change_cipher_spec records
        while true:
            if len(self.hsbuf) >= 4:
                let n = rd24(self.hsbuf, 1)
                if n > (1048576 if self.role == "client" else 131072):
                    fail("handshake message too large")      # never buffer what the peer merely announces
                if len(self.hsbuf) >= 4 + n:
                    let raw = self.hsbuf.slice(0, 4 + n)
                    self.hsbuf = self.hsbuf.slice(4 + n)
                    return [raw[0], raw.slice(4), raw]
            if self.quic != nil:
                let d = self.quic.pull(self.rd_level)
                while d == nil:
                    qyield()
                    d = self.quic.pull(self.rd_level)
                self.hsbuf = sslcore.concat([self.hsbuf, d])
                continue
            let r = self.read_record(ms)
            if r == nil:
                fail("handshake timed out")
            if r[0] == T_CCS:
                junk += 1
                if junk > 32:
                    fail("too many change_cipher_spec records")
                continue
            if r[0] == T_ALERT:
                self.on_alert(r[1])
                fail("alert during the handshake")
            if r[0] != T_HS:
                fail("unexpected record type " .. to_string(r[0]) .. " during the handshake")
            if len(r[1]) == 0:
                junk += 1
                if junk > 32:
                    fail("too many empty handshake records")
            self.hsbuf = sslcore.concat([self.hsbuf, r[1]])

    func on_alert(self, b):
        if len(b) >= 2 and b[1] == 0:
            self.eof = true
            return nil
        let d = b[1] if len(b) >= 2 else 0
        self.eof = true
        fail("alert " .. to_string(d) .. " from the peer")

    func th(self):
        if self.v12 and self.pver < 0x0303:
            let t = sslcore.concat(self.transcript)
            return sslcore.concat([sslcore.hash(5, t), sslcore.hash(1, t)])        # TLS 1.0/1.1: MD5 || SHA-1
        return sslcore.hash(self.suite.hash, sslcore.concat(self.transcript))

    # the PRF hash of a TLS 1.2 connection (0 selects the MD5/SHA-1 PRF of TLS 1.0/1.1)
    func ph(self):
        return 0 if self.pver < 0x0303 else self.suite.hash

    # TLS 1.2 and older: the traffic keys from the master secret (client says which end we are); the read side waits for the peer's ChangeCipherSpec
    func keys12(self, master, crnd, srnd, client):
        let h = self.ph()
        let kl = self.suite.klen
        let wk = nil
        let wiv = nil
        let rk = nil
        let riv = nil
        if self.suite.aead == "cbc":
            let il = 16 if self.pver == 0x0301 else 0
            let kb = prf(h, master, "key expansion", sslcore.concat([srnd, crnd]), 40 + 2 * kl + 2 * il)
            let ck = kb.slice(40, 40 + kl)
            let sk = kb.slice(40 + kl, 40 + 2 * kl)
            let civ = kb.slice(40 + 2 * kl, 40 + 2 * kl + il) if il > 0 else sslcore.concat([[0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]])
            let siv = kb.slice(40 + 2 * kl + il, 40 + 2 * kl + 2 * il) if il > 0 else civ
            self.wr.mac = kb.slice(0, 20) if client else kb.slice(20, 40)
            self.rd.mac = kb.slice(20, 40) if client else kb.slice(0, 20)
            wk = ck if client else sk
            wiv = civ if client else siv
            rk = sk if client else ck
            riv = siv if client else civ
        else:
            let il = 4 if self.suite.aead == "gcm" else 12
            let kb = prf(h, master, "key expansion", sslcore.concat([srnd, crnd]), 2 * kl + 2 * il)
            let ck = kb.slice(0, kl)
            let sk = kb.slice(kl, 2 * kl)
            let civ = kb.slice(2 * kl, 2 * kl + il)
            let siv = kb.slice(2 * kl + il, 2 * kl + 2 * il)
            wk = ck if client else sk
            wiv = civ if client else siv
            rk = sk if client else ck
            riv = siv if client else civ
        self.wr.key = wk
        self.wr.iv = wiv
        self.wr.aead = self.suite.aead
        self.wr.seq = 0
        self.rd.key = rk
        self.rd.iv = riv
        self.rd.aead = self.suite.aead
        self.rd.seq = 0
        self.rd.pending = true

    # ---- keys ----
    # the client_early_traffic_secret direction (RFC 8446 7.1) for a PSK of ss (client) or a ticket tk (server) and the ClientHello message ch
    func early_dir(self, ss, ch):
        let h = ss.hash
        let hl = 32 if h == 256 else 48
        let early = sslcore.hkdf_extract(h, [], ss.psk)
        let c_e = expand_label(h, early, "c e traffic", sslcore.hash(h, ch), hl)
        self.early_secret = c_e
        let d = Dir()
        d.key = expand_label(h, c_e, "key", [], ss.suite.klen)
        d.iv = expand_label(h, c_e, "iv", [], 12)
        d.seq = 0
        d.aead = ss.suite.aead
        d.on = true
        return d

    func set_dir(self, dir, secret):
        let h = self.suite.hash
        dir.key = expand_label(h, secret, "key", [], self.suite.klen)
        dir.iv = expand_label(h, secret, "iv", [], 12)
        dir.seq = 0
        dir.aead = self.suite.aead
        dir.on = true
        if self.quic != nil:
            let is_read = dir == self.rd
            if is_read:
                self.rd_level += 1
            else:
                self.wr_level += 1
            self.quic.on_keys(is_read, self.rd_level if is_read else self.wr_level, secret, self.suite)

    func fin_data(self, secret, thash):
        let h = self.suite.hash
        let fk = expand_label(h, secret, "finished", [], len(thash))
        return sslcore.hmac(h, fk, thash)

    # ---- the client ----
    # a fresh key share for a group: [private, public]
    func make_share(self, group):
        if group == 0x11ec:
            let kg = sslcore.mlkem_keygen(sslcore.random(64))
            let xpriv = sslcore.random(32)
            return [[kg.slice(1184), xpriv], sslcore.concat([kg.slice(0, 1184), sslcore.x25519_base(xpriv)])]
        if group == 29:
            let priv = sslcore.random(32)
            return [priv, sslcore.x25519_base(priv)]
        let curve = curve_of(group)
        let priv = sslcore.random((curve + 7) // 8)
        let pub = sslcore.ec_pub(curve, priv)
        if pub == nil:
            fail("could not make a key share")
        return [priv, pub]

    func client_hello(self, rnd, sid, group, pub, cookie, prefix = []):
        let exts = []
        let sni_name = self.ech_public_name if self.ech_phase == "outer" else self.server_name
        if sni_name != nil:
            exts.append(ext(0, vec16(sslcore.concat([[0], vec16(sslcore.from_str(sni_name))]))))
        if self.ech_phase == "inner":
            exts.append(ext(0xfe0d, [1]))
        elif self.ech_phase == "outer":
            exts.append(self.ech_outer_ext)
        elif self.ech_grease and self.ech_config_list == nil:
            let gl = 144 + 32 * (sslcore.random(1)[0] % 4)                   # a plausible payload size: 144 .. 240
            exts.append(ext(0xfe0d, sslcore.concat([[0], u16(1), u16(1), sslcore.random(1), vec16(sslcore.random(32)), vec16(sslcore.random(gl))])))
        if self.ocsp != nil:
            exts.append(ext(5, [1, 0, 0, 0, 0]))                  # status_request: ocsp, no responder ids, no extensions
        if self.quic_tp != nil:
            exts.append(ext(0x39, self.quic_tp))
        if self.cert_compress:
            let calgs = []
            for a in self.cert_algs:
                calgs.append(u16(a))
            exts.append(ext(27, vec8(sslcore.concat(calgs))))      # compress_certificate
        exts.append(ext(10, vec16(sslcore.concat([u16(0x11ec), u16(29), u16(23), u16(24), u16(25)] if self.pq else [u16(29), u16(23), u16(24), u16(25)]))))
        exts.append(ext(13, vec16(sslcore.concat([u16(0x0804), u16(0x0805), u16(0x0403), u16(0x0503), u16(0x0603), u16(0x0807), u16(0x0401), u16(0x0501)]))))
        let has13 = false
        let has12 = false
        for id in self.offer:
            if SUITES[id] != nil and SUITES[id].v12 == true:
                has12 = true
            else:
                has13 = true
        let vers = []
        if has13:
            vers.extend([3, 4])
        if has12:
            vers.extend([3, 3])
            if self.min_version <= 0x0302:
                vers.extend([3, 2])
            if self.min_version <= 0x0301:
                vers.extend([3, 1])
        exts.append(ext(43, vec8(vers)))
        exts.append(ext(51, vec16(sslcore.concat([u16(group), vec16(pub)]))))
        if has12:
            exts.append(ext(11, vec8([0])))               # ec_point_formats: uncompressed
            exts.append(ext(23, []))                      # extended_master_secret
            exts.append(ext(0xff01, vec8([])))            # renegotiation_info (initial handshake)
            exts.append(ext(35, self.session.ticket if (self.session != nil and self.session.v12 == true) else []))   # session_ticket (RFC 5077): empty asks for one, a ticket resumes
        if cookie != nil:
            exts.append(ext(44, vec16(cookie)))
        if self.alpn != nil:
            let names = []
            for a in self.alpn:
                names.append(vec8(sslcore.from_str(a)))
            exts.append(ext(16, vec16(sslcore.concat(names))))
        let offered = []
        for id in self.offer:
            offered.append(u16(id))
        let ss = self.session
        if ss != nil and ss.v12 == true:
            ss = nil                                                         # a TLS 1.2 ticket is offered in its own extension, not as a PSK
        let hl = 0
        exts.append(ext(45, vec8([1])))                                      # psk_key_exchange_modes: psk_dhe_ke (always: servers only issue tickets when asked)
        let want_early = false
        if ss != nil and cookie == nil and ss.suite != nil:
            if self.quic == nil:
                want_early = self.early_data != nil and (ss.max_early ?? 0) >= len(self.early_data) and len(self.early_data) > 0
            else:
                # RFC 9001 4.6: 0-RTT in QUIC needs max_early_data_size 0xffffffff, the same ALPN as the ticket's connection and its remembered transport parameters
                want_early = self.quic_early and (ss.max_early ?? 0) == 0xffffffff and ss.alpn != nil and self.alpn != nil and self.alpn.contains(ss.alpn) and ss.quic_tp != nil
        if want_early:
            exts.append(ext(42, []))
            self.early_offered = true
        elif cookie != nil:
            self.early_offered = false
        if ss != nil:
            hl = 32 if ss.hash == 256 else 48
            let age = 0
            if self.now != nil and ss.received != nil:
                age = ((self.now - ss.received) * 1000 + ss.age_add) & 0xffffffff
            else:
                age = ss.age_add
            let ident = sslcore.concat([vec16(ss.ticket), u32(age)])
            let zero_binder = []
            for i in range(hl):
                zero_binder.append(0)
            exts.append(ext(41, sslcore.concat([vec16(ident), vec16(vec8(zero_binder))])))      # must be the last extension
        let body = sslcore.concat([[3, 3], rnd, vec8(sid), vec16(sslcore.concat(offered)), [1, 0], vec16(sslcore.concat(exts))])
        let m = hs_msg(H_CLIENT_HELLO, body)
        if ss != nil:
            # the binder covers the ClientHello up to (not including) the binders list (RFC 8446 4.2.11.2)
            let h = ss.hash
            let early = sslcore.hkdf_extract(h, [], ss.psk)
            let bk = expand_label(h, early, "res binder", sslcore.hash(h, []), hl)
            let fk = expand_label(h, bk, "finished", [], hl)
            let cut = len(m) - (3 + hl)
            let parts = []
            for p in prefix:
                parts.append(p)
            parts.append(m.slice(0, cut))
            let th = sslcore.hash(h, sslcore.concat(parts))
            let binder = sslcore.hmac(h, fk, th)
            m = sslcore.concat([m.slice(0, len(m) - hl), binder])
        return m

    func handshake(self):
        try:
            if self.role == "client":
                self.handshake_client()
            else:
                self.handshake_server()
            self.hs_done = true
        catch e:
            let why = to_string(e)
            if why.find("ETLS", 0) < 0:
                why = "<ETLS: malformed handshake message (" .. why .. ")>"
                self.fatal_alert(why)
                throw error("ETLS", "malformed handshake message (" .. to_string(e) .. ")")
            self.fatal_alert(why)
            throw e

    # tell the peer we are giving up (best effort), with the closest alert description
    func fatal_alert(self, why):
        if self.sent_alert:
            return nil
        self.sent_alert = true
        let d = 40
        if why.find("bad record MAC", 0) >= 0:
            d = 20
        elif why.find("certificate rejected", 0) >= 0:
            d = 42
        elif why.find("no common protocol version", 0) >= 0 or why.find("does not speak", 0) >= 0:
            d = 70
        elif why.find("malformed", 0) >= 0 or why.find("bad ", 0) >= 0 and why.find("signature", 0) < 0:
            d = 50
        elif why.find("ECH was rejected", 0) >= 0:
            d = 121
        elif why.find("expected", 0) >= 0:
            d = 10
        elif why.find("signature", 0) >= 0 or why.find("Finished", 0) >= 0:
            d = 51
        self.last_alert = d
        try:
            self.send_record(T_ALERT, [2, d])
        catch e2:
            pass

    # the ECHConfig to use: the first one with X25519, HKDF-SHA256 and a supported AEAD
    func ech_select(self):
        let cfgs = sslech.parse_list(self.ech_config_list)
        for c in cfgs:
            if c.kem != sslech.KEM_X25519 or len(c.pk) != 32:
                continue
            for su in c.suites:
                if su[0] == sslech.KDF_SHA256 and (su[1] == sslech.AEAD_AES128 or su[1] == sslech.AEAD_CHACHA):
                    return {cfg: c, kdf: su[0], aead: su[1]}
        return nil

    # ClientHelloOuter carrying the encrypted ClientHelloInner (RFC 9849 6.1)
    func ech_make_outer(self, ech, inner, sid, group, pub, cookie = nil, second = false):
        let body = inner.slice(4)
        let sl = body[34]
        let enc_body = sslcore.concat([body.slice(0, 34), [0], body.slice(35 + sl)])
        let pad = ech.cfg.max_name - len(self.server_name) if len(self.server_name) < ech.cfg.max_name else 0
        pad += (32 - (len(enc_body) + pad) % 32) % 32
        let zeros = []
        for i in range(pad):
            zeros.append(0)
        let encoded = sslcore.concat([enc_body, zeros])
        let r = nil
        if second:
            r = [[], self.ech_state[1]]                              # the same HPKE context: the second ClientHelloOuter carries no new encapsulated key
        else:
            r = sslech.setup_sender(ech.cfg.pk, sslech.info_for(ech.cfg.config), ech.kdf, ech.aead)
            self.ech_state = r
        let plen = len(encoded) + 16
        let pz = []
        for i in range(plen):
            pz.append(0)
        let mk = (payload) => ext(0xfe0d, sslcore.concat([[0], u16(ech.kdf), u16(ech.aead), [ech.cfg.id], vec16(r[0]), vec16(payload)]))
        self.ech_phase = "outer"
        self.ech_public_name = ech.cfg.public_name
        self.ech_outer_ext = mk(pz)
        let orand = self.ech_orand if second else sslcore.random(32)
        self.ech_orand = orand
        let outer0 = self.client_hello(orand, sid, group, pub, cookie)
        let ct = sslech.seal(r[1], outer0.slice(4), encoded)
        self.ech_outer_ext = mk(ct)
        let outer = self.client_hello(orand, sid, group, pub, cookie)
        self.ech_phase = nil
        return outer

    # the accept_confirmation of RFC 9849 7.2: does the ServerHello sh confirm the ClientHelloInner?
    func ech_confirm(self, inner_random, parts, sh, h):
        let hl = 32 if h == 256 else 48
        let zeros = []
        for i in range(8):
            zeros.append(0)
        let zsh = sslcore.concat([sh.slice(0, 30), zeros, sh.slice(38)])
        let sec = sslcore.hkdf_extract(h, [], inner_random)
        let conf = expand_label(h, sec, "ech accept confirmation", sslcore.hash(h, sslcore.concat([sslcore.concat(parts), zsh])), 8)
        return sslcore.eq(conf, sh.slice(30, 38))

    func handshake_client(self):
        let ech = nil
        if self.ech_config_list != nil:
            ech = self.ech_select()
            if ech == nil:
                fail("no usable ECHConfig")
            if self.server_name == nil:
                fail("ECH needs a server_name")
            self.session = nil
            self.early_data = nil
            let only13 = []
            for id in self.offer:
                if SUITES[id] != nil and SUITES[id].v12 != true:
                    only13.append(id)
            self.offer = only13                                      # the ClientHelloInner must not offer TLS 1.2
        let ss = self.session
        if ss != nil:
            # a ticket is only good for the same server name, and only while its lifetime lasts (a week at most)
            let stale = false
            if self.now != nil and ss.received != nil and (self.now - ss.received > ss.lifetime or self.now - ss.received > 604800):
                stale = true
            if ss.server_name != self.server_name or stale:
                self.session = nil
        let rnd = sslcore.random(32)
        let sid = sslcore.random(32) if self.quic == nil else sslcore.concat([[]])
        let group = 0x11ec if self.pq else 29
        let share = self.make_share(group)
        let ch = nil
        let ch_inner = nil
        if ech != nil:
            self.ech_phase = "inner"
            ch_inner = self.client_hello(rnd, sid, group, share[1], nil)
            self.ech_phase = nil
            ch = self.ech_make_outer(ech, ch_inner, sid, group, share[1])
        else:
            ch = self.client_hello(rnd, sid, group, share[1], nil)
        self.send_record(T_HS, ch)
        let early_dir = nil
        if self.early_offered and self.quic != nil:
            self.early_dir(self.session, ch)
            self.quic.on_early_keys(false, self.early_secret, self.session.suite)
        elif self.early_offered:
            early_dir = self.early_dir(self.session, ch)
            let save = self.wr
            self.wr = early_dir
            let o = 0
            while o < len(self.early_data):
                let n = 16384 if len(self.early_data) - o > 16384 else len(self.early_data) - o
                self.send_record(T_APP, self.early_data.slice(o, o + n))
                o += n
            self.wr = save
        # the ServerHello is read before the hash is known: keep the raw messages until the suite is chosen
        let sh = self.read_hs(10000)
        if sh[0] != H_SERVER_HELLO:
            fail("expected a ServerHello")
        let retried = false
        let transcript = nil
        if len(sh[1]) >= 34 and sslcore.hex(sh[1].slice(2, 34)) == HRR_RANDOM:
            # HelloRetryRequest (RFC 8446 4.1.4): the server wants another group; start over with the same random and session id
            let hrr = self.parse_server_hello(sh[1])
            if hrr.group == nil or hrr.group == group or not (hrr.group == 23 or hrr.group == 24 or hrr.group == 25 or hrr.group == 29):
                fail("the HelloRetryRequest asks for a group we cannot use")
            if hrr.version != 0x0304:
                fail("the server does not speak TLS 1.3")
            self.suite = hrr.suite
            group = hrr.group
            share = self.make_share(group)
            let h0 = self.suite.hash
            let hl0 = 32 if h0 == 256 else 48
            let ch2 = nil
            let pre = nil
            if ech != nil:
                # RFC 9849 6.1.5: the HRR confirms ECH with 8 bytes in its encrypted_client_hello extension
                let hrr_ok = false
                let hb = sh[1]
                let eo = 34 + 1 + hb[34] + 3
                let el = rd16(hb, eo)
                eo += 2
                let end = eo + el
                while eo + 4 <= end:
                    if rd16(hb, eo) == 0xfe0d and rd16(hb, eo + 2) == 8:
                        let z8 = []
                        for i in range(8):
                            z8.append(0)
                        let zb = sslcore.concat([sh[2].slice(0, 4 + eo + 4), z8, sh[2].slice(4 + eo + 12)])
                        let sec = sslcore.hkdf_extract(h0, [], ch_inner.slice(6, 38))
                        let conf = expand_label(h0, sec, "hrr ech accept confirmation", sslcore.hash(h0, sslcore.concat([[254, 0, 0, hl0], sslcore.hash(h0, ch_inner), zb])), 8)
                        hrr_ok = sslcore.eq(conf, hb.slice(eo + 4, eo + 12))
                    eo += 4 + rd16(hb, eo + 2)
                self.ech_hrr_ok = hrr_ok
                pre = [sslcore.concat([[254, 0, 0, hl0], sslcore.hash(h0, ch_inner if hrr_ok else ch)]), sh[2]]
                self.ech_phase = "inner"
                let inner2 = self.client_hello(rnd, sid, group, share[1], hrr.cookie)
                self.ech_phase = nil
                let outer2 = self.ech_make_outer(ech, inner2, sid, group, share[1], hrr.cookie, true)
                ch_inner = inner2 if hrr_ok else ch_inner
                ch2 = outer2
                transcript = [pre[0], pre[1], inner2 if hrr_ok else outer2]
            else:
                pre = [sslcore.concat([[254, 0, 0, hl0], sslcore.hash(h0, ch)]), sh[2]]
                ch2 = self.client_hello(rnd, sid, group, share[1], hrr.cookie, pre)
                transcript = [pre[0], pre[1], ch2]
            self.send_record(T_HS, ch2)
            retried = true
            sh = self.read_hs(10000)
            if sh[0] != H_SERVER_HELLO:
                fail("expected a ServerHello")
            if len(sh[1]) >= 34 and sslcore.hex(sh[1].slice(2, 34)) == HRR_RANDOM:
                fail("a second HelloRetryRequest")
        else:
            transcript = [ch]
        let sv = self.parse_server_hello(sh[1])
        if sv.version != 0x0304 and sv.legacy < 0x0303 and sv.legacy >= 0x0301 and sv.legacy < self.min_version:
            fail("the server does not speak TLS 1.2 (it chose " .. to_string(sv.legacy) .. ")")
        if sv.version != 0x0304 and sv.legacy >= 0x0301 and sv.legacy <= 0x0303 and sv.suite.v12 == true:
            if retried:
                fail("the server changed the protocol version after the HelloRetryRequest")
            self.handshake_client12(ch, rnd, sid, sh, sv, group, share)
            return nil
        if sv.suite.v12 == true:
            fail("a TLS 1.2 cipher suite in a TLS 1.3 ServerHello")
        if retried and sv.suite != self.suite:
            fail("the cipher suite changed after the HelloRetryRequest")
        self.suite = sv.suite
        if sv.version != 0x0304:
            fail("the server does not speak TLS 1.3")
        if sv.group != group or sv.share == nil:
            fail("the server chose a key exchange group that was not offered")
        if ech != nil:
            if retried:
                self.ech_accepted = self.ech_hrr_ok and self.ech_confirm(rnd, transcript, sh[2], sv.suite.hash)
            else:
                self.ech_accepted = self.ech_confirm(rnd, [ch_inner], sh[2], sv.suite.hash)
                transcript = [ch_inner if self.ech_accepted else ch]
            if not self.ech_accepted:
                self.verify_name = ech.cfg.public_name
        transcript.append(sh[2])
        self.transcript = transcript
        self.kx_group = group
        let shared = nil
        if group == 0x11ec:
            if len(sv.share) != 1120:
                fail("bad key share")
            let xs = sslcore.x25519(share[0][1], sv.share.slice(1088))
            if xs == nil:
                fail("bad key share")
            shared = sslcore.concat([sslcore.mlkem_decaps(sv.share.slice(0, 1088), share[0][0]), xs])
        elif group == 29:
            if len(sv.share) != 32:
                fail("bad key share")
            shared = sslcore.x25519(share[0], sv.share)
        else:
            shared = sslcore.ecdh(curve_of(group), sv.share, share[0])
        if shared == nil:
            fail("bad key share")
        let h = self.suite.hash
        let hl = 32 if h == 256 else 48
        let zeros = []
        for i in range(hl):
            zeros.append(0)
        let early = sslcore.hkdf_extract(h, [], zeros)
        if sv.psk != nil:
            if self.session == nil or sv.psk != 0 or self.session.hash != h:
                fail("the server selected a pre-shared key we did not offer")
            early = sslcore.hkdf_extract(h, [], self.session.psk)
            self.resumed = true
        let empty_hash = sslcore.hash(h, [])
        let derived = expand_label(h, early, "derived", empty_hash, hl)
        let hs = sslcore.hkdf_extract(h, derived, shared)
        let t1 = self.th()
        let c_hs = expand_label(h, hs, "c hs traffic", t1, hl)
        let s_hs = expand_label(h, hs, "s hs traffic", t1, hl)
        self.set_dir(self.rd, s_hs)
        self.set_dir(self.wr, c_hs)
        # the rest of the server flight is protected: keep reading records with the handshake keys, but our own CH was plain
        self.wr.on = false
        let cert_req = false
        let req_ctx = []
        let req_algs = nil
        let msg = self.read_hs(10000)
        if msg[0] != H_ENC_EXT:
            fail("expected EncryptedExtensions")
        self.parse_enc_ext(msg[1])
        self.transcript.append(msg[2])
        msg = self.read_hs(10000)
        if not self.resumed:
            if msg[0] == H_CERT_REQ:
                cert_req = true
                let rq = msg[1]
                if len(rq) < 3:
                    fail("bad CertificateRequest")
                req_ctx = rq.slice(1, 1 + rq[0])
                let eo = 1 + rq[0] + 2
                while eo + 4 <= len(rq):
                    let et = rd16(rq, eo)
                    let el2 = rd16(rq, eo + 2)
                    if et == 13 and el2 >= 2:
                        req_algs = []
                        for ai in range(2, el2, 2):
                            req_algs.append(rd16(rq, eo + 4 + ai))
                    eo += 4 + el2
                self.transcript.append(msg[2])
                msg = self.read_hs(10000)
            let cmsg = msg
            if msg[0] == H_COMP_CERT and self.cert_compress:
                msg = self.decompress_cert(msg[1])
            if msg[0] != H_CERT:
                fail("expected Certificate")
            self.peer_chain = self.parse_certs(msg[1])
            self.check_staple()
            self.transcript.append(cmsg[2])
            let th_cert = self.th()
            msg = self.read_hs(10000)
            if msg[0] != H_CERT_VERIFY:
                fail("expected CertificateVerify")
            self.check_cert_verify(msg[1], th_cert)
            self.transcript.append(msg[2])
            msg = self.read_hs(10000)
        let th_cv = self.th()
        # (a resumed handshake authenticates the server through the PSK: no Certificate)
        if msg[0] != H_FINISHED:
            fail("expected Finished")
        if not sslcore.eq(msg[1], self.fin_data(s_hs, th_cv)):
            fail("bad Finished from the server")
        if ech != nil and not self.ech_accepted:
            fail("ECH was rejected by the server")
        self.transcript.append(msg[2])
        let th_sf = self.th()
        if self.early_accepted and early_dir != nil and self.quic == nil:
            let eoed = hs_msg(5, [])
            let save = self.wr
            self.wr = early_dir
            self.send_record(T_HS, eoed)
            self.wr = save
            self.transcript.append(eoed)
        # our flight
        self.wr.on = true
        if cert_req:
            let entries = []
            if self.client_chain != nil and self.client_key != nil:
                for der in self.client_chain:
                    entries.append(sslcore.concat([u24(len(der)), der, [0, 0]]))
            let em = hs_msg(H_CERT, sslcore.concat([vec8(req_ctx), vec24(sslcore.concat(entries))]))
            self.send_record(T_HS, em)
            self.transcript.append(em)
            if len(entries) > 0:
                let cctx = sslcore.concat([sslcore.from_str("                                                                "), sslcore.from_str("TLS 1.3, client CertificateVerify"), [0], self.th()])
                let sg = self.client_sign(cctx, req_algs)
                if sg == nil:
                    fail("no signature scheme for the client certificate is acceptable to the server")
                let cvm = hs_msg(H_CERT_VERIFY, sslcore.concat([u16(sg[0]), vec16(sg[1])]))
                self.send_record(T_HS, cvm)
                self.transcript.append(cvm)
        let fin = hs_msg(H_FINISHED, self.fin_data(c_hs, self.th()))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        # application keys
        let derived2 = expand_label(h, hs, "derived", empty_hash, hl)
        let master = sslcore.hkdf_extract(h, derived2, zeros)
        self.res_master = expand_label(h, master, "res master", self.th(), hl)
        self.secret_r = expand_label(h, master, "s ap traffic", th_sf, hl)
        self.secret_w = expand_label(h, master, "c ap traffic", th_sf, hl)
        self.exp_master = expand_label(h, master, "exp master", th_sf, hl)
        self.log_secret("CLIENT_HANDSHAKE_TRAFFIC_SECRET", rnd, c_hs)
        self.log_secret("SERVER_HANDSHAKE_TRAFFIC_SECRET", rnd, s_hs)
        self.log_secret("CLIENT_TRAFFIC_SECRET_0", rnd, self.secret_w)
        self.log_secret("SERVER_TRAFFIC_SECRET_0", rnd, self.secret_r)
        self.log_secret("EXPORTER_SECRET", rnd, self.exp_master)
        self.set_dir(self.rd, self.secret_r)
        self.set_dir(self.wr, self.secret_w)
        self.hsbuf = sslcore.concat([[]])

    # ServerHello / HelloRetryRequest body -> {suite, version, group, share, cookie}
    func parse_server_hello(self, b):
        if len(b) < 38:
            fail("short ServerHello")
        let o = 34
        let sidlen = b[o]
        o += 1 + sidlen
        if o + 5 > len(b):
            fail("short ServerHello")
        let cs = rd16(b, o)
        o += 3
        let r = {suite: SUITES[cs], version: 0, legacy: rd16(b, 0), psk: nil, group: nil, share: nil, cookie: nil, ems: false, alpn: nil, reneg_ok: true, sid: b.slice(35, 35 + b[34]), ticket_ext: false}
        if r.suite == nil:
            fail("the server chose an unsupported cipher suite")
        let elen = rd16(b, o)
        o += 2
        let end = o + elen
        if end > len(b):
            fail("bad ServerHello extensions")
        while o + 4 <= end:
            let t = rd16(b, o)
            let l = rd16(b, o + 2)
            if o + 4 + l > end:
                fail("bad ServerHello extension")
            let v = b.slice(o + 4, o + 4 + l)
            if t == 43 and l == 2:
                r.version = rd16(v, 0)
            elif t == 51:
                if l == 2:
                    r.group = rd16(v, 0)             # HelloRetryRequest: just the selected group
                elif l >= 4:
                    r.group = rd16(v, 0)
                    if rd16(v, 2) != l - 4:
                        fail("bad key share")
                    r.share = v.slice(4, l)
            elif t == 44:
                r.cookie = v.slice(2, l)
            elif t == 41 and l == 2:
                r.psk = rd16(v, 0)
            elif t == 23:
                r.ems = true
            elif t == 35:
                r.ticket_ext = true
            elif t == 5:
                r.status = true
            elif t == 0xff01:
                r.reneg_ok = (l == 1 and v[0] == 0)
            elif t == 16 and l >= 4:
                r.alpn = sslcore.to_str(v.slice(3, 3 + v[2]))
            o += 4 + l
        return r

    # ---- TLS 1.2 client (ECDHE + AEAD suites, extended master secret required) ----
    func handshake_client12(self, ch, rnd, sid, sh, sv, group, share):
        self.v12 = true
        self.suite = sv.suite
        self.pver = sv.legacy
        self.rminor = sv.legacy & 255
        let srnd = sh[1].slice(2, 34)
        if self.pver < 0x0303:
            if self.suite.aead != "cbc":
                fail("an AEAD cipher suite below TLS 1.2")
            if sslcore.hex(srnd.slice(24, 32)) == DOWNGRADE_12 or sslcore.hex(srnd.slice(24, 32)) == DOWNGRADE_11:
                fail("TLS downgrade detected")
        let offered13 = false
        for id in self.offer:
            if SUITES[id] != nil and SUITES[id].v12 != true:
                offered13 = true
        if offered13 and sslcore.hex(srnd.slice(24, 32)) == DOWNGRADE_12:
            fail("TLS downgrade detected")             # (a client that never offered TLS 1.3 cannot have been downgraded)
        if not sv.ems and self.require_ems:
            fail("the server does not support extended master secret")
        if not sv.reneg_ok:
            fail("bad renegotiation_info")
        self.negotiated_alpn = sv.alpn
        let h = self.ph()
        self.transcript = [ch, sh[2]]
        let ss = self.session
        if ss != nil and ss.v12 == true and len(sv.sid) > 0 and sslcore.eq(sv.sid, sid):
            # the server accepted our ticket: abbreviated handshake (RFC 5077): its CCS + Finished first, then ours
            if sv.suite != ss.suite or sv.ems != ss.ems or sv.legacy != ss.pver:
                fail("the server resumed a session with different parameters")
            self.resumed = true
            let master = ss.master
            self.master12 = master
            self.cr12 = rnd
            self.sr12 = srnd
            self.log_secret("CLIENT_RANDOM", rnd, master)
            self.keys12(master, rnd, srnd, true)
            let m = self.read_hs(10000)
            if m[0] == H_NEW_TICKET:
                self.take_ticket12(m[1], master, sv.ems)
                self.transcript.append(m[2])
                m = self.read_hs(10000)
            if m[0] != H_FINISHED or not self.rd.on:
                fail("expected the server's Finished")
            if not sslcore.eq(m[1], prf(h, master, "server finished", self.th(), 12)):
                fail("bad Finished from the server")
            self.transcript.append(m[2])
            self.send_plain(T_CCS, [1])
            self.wr.on = true
            let cf = hs_msg(H_FINISHED, prf(h, master, "client finished", self.th(), 12))
            self.send_record(T_HS, cf)
            self.transcript.append(cf)
            self.hsbuf = sslcore.concat([[]])
            return nil
        let msg = self.read_hs(10000)
        if msg[0] != H_CERT:
            fail("expected Certificate")
        self.peer_chain = self.parse_certs(msg[1], true)
        self.transcript.append(msg[2])
        let have = false
        if self.ocsp != nil and sv.status == true:
            msg = self.read_hs(10000)
            have = true
            if msg[0] == 22:                                   # CertificateStatus
                let cs = msg[1]
                if len(cs) >= 4 and cs[0] == 1 and rd24(cs, 1) + 4 == len(cs):
                    self.peer_staple = cs.slice(4)
                self.transcript.append(msg[2])
                have = false
        self.check_staple()
        let leaf = self.peer_chain[0]
        if (self.suite.kx == "rsa") != (leaf.key_alg == "1.2.840.113549.1.1.1" or leaf.key_alg == "1.2.840.113549.1.1.10"):
            fail("the certificate key does not fit the cipher suite")
        if not have:
            msg = self.read_hs(10000)
        if msg[0] != H_SERVER_KEY_EXCHANGE:
            fail("expected ServerKeyExchange")
        let ske = msg[1]
        self.transcript.append(msg[2])
        if len(ske) < 9 or ske[0] != 3:
            fail("unsupported key exchange parameters")
        let sgroup = rd16(ske, 1)
        let plen = ske[3]
        if 4 + plen + 4 > len(ske):
            fail("short ServerKeyExchange")
        let spoint = ske.slice(4, 4 + plen)
        let so = 4 + plen
        let scheme = 0
        if self.pver < 0x0303:
            scheme = 0xff01 if (leaf.key_alg == "1.2.840.113549.1.1.1") else 0x0203       # no signature_algorithms field: RSA over MD5 || SHA-1, ECDSA over SHA-1
        else:
            scheme = rd16(ske, so)
            so += 2
        let siglen = rd16(ske, so)
        if so + 2 + siglen != len(ske):
            fail("bad ServerKeyExchange")
        let sig = ske.slice(so + 2)
        self.check_ske_sig(leaf, scheme, sslcore.concat([rnd, srnd, ske.slice(0, 4 + plen)]), sig)
        if sgroup != 29 and sgroup != 23 and sgroup != 24 and sgroup != 25:
            fail("the server chose a group that was not offered")
        msg = self.read_hs(10000)
        let cert_req = false
        let req_algs = nil
        if msg[0] == H_CERT_REQ:
            cert_req = true
            let rq = msg[1]
            if self.pver >= 0x0303 and len(rq) >= 1 and 1 + rq[0] + 2 <= len(rq):
                let ao = 1 + rq[0]
                let al = rd16(rq, ao)
                req_algs = []
                for ai in range(0, al - 1, 2):
                    if ao + 2 + ai + 2 <= len(rq):
                        req_algs.append(rd16(rq, ao + 2 + ai))
            self.transcript.append(msg[2])
            msg = self.read_hs(10000)
        if msg[0] != H_SERVER_HELLO_DONE or len(msg[1]) != 0:
            fail("expected ServerHelloDone")
        self.transcript.append(msg[2])
        # our flight: [empty Certificate], ClientKeyExchange, ChangeCipherSpec, Finished
        let signing = false
        if cert_req:
            let entries = []
            if self.client_chain != nil and self.client_key != nil:
                for der in self.client_chain:
                    entries.append(sslcore.concat([u24(len(der)), der]))
                signing = true
            let em = hs_msg(H_CERT, vec24(sslcore.concat(entries)))
            self.send_record(T_HS, em)
            self.transcript.append(em)
        let mine = self.make_share(sgroup)
        let pre = nil
        if sgroup == 29:
            if plen != 32:
                fail("bad key share")
            pre = sslcore.x25519(mine[0], spoint)
        else:
            pre = sslcore.ecdh(curve_of(sgroup), spoint, mine[0])
        if pre == nil:
            fail("bad key share")
        let cke = hs_msg(H_CLIENT_KEY_EXCHANGE, vec8(mine[1]))
        self.send_record(T_HS, cke)
        self.transcript.append(cke)
        let sess_hash = self.th()                      # RFC 7627: up to and including the ClientKeyExchange (not the CertificateVerify)
        if signing:
            let cvm = nil
            if self.pver < 0x0303:
                let ls = sslkey.legacy_scheme(self.client_key)         # TLS 1.0/1.1: no scheme on the wire; RSA over MD5 || SHA-1, ECDSA over SHA-1
                if ls == nil:
                    fail("this client key cannot sign for TLS 1.0/1.1")
                cvm = hs_msg(H_CERT_VERIFY, vec16(sslkey.sign(self.client_key, ls, sslcore.concat(self.transcript))))
            else:
                let sg = self.client_sign(sslcore.concat(self.transcript), req_algs)
                if sg == nil:
                    fail("no signature scheme for the client certificate is acceptable to the server")
                cvm = hs_msg(H_CERT_VERIFY, sslcore.concat([u16(sg[0]), vec16(sg[1])]))
            self.send_record(T_HS, cvm)
            self.transcript.append(cvm)
        let master = nil
        if sv.ems:
            master = prf(h, pre, "extended master secret", sess_hash, 48)
        else:
            # servers without RFC 7627 (BearSSL 0.6, old embedded stacks): the classic master secret. The attacks it allows need session
            # resumption or renegotiation, and this client does neither in TLS 1.2; set require_ems = true to refuse such servers anyway.
            master = prf(h, pre, "master secret", sslcore.concat([rnd, srnd]), 48)
        self.master12 = master
        self.cr12 = rnd
        self.sr12 = srnd
        self.log_secret("CLIENT_RANDOM", rnd, master)
        self.send_plain(T_CCS, [1])
        self.keys12(master, rnd, srnd, true)
        self.wr.on = true
        let fin = hs_msg(H_FINISHED, prf(h, master, "client finished", self.th(), 12))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        while true:
            msg = self.read_hs(10000)
            if msg[0] == H_NEW_TICKET:
                self.take_ticket12(msg[1], master, sv.ems)
                self.transcript.append(msg[2])
                continue
            if msg[0] != H_FINISHED:
                fail("expected the server's Finished")
            if not self.rd.on:
                fail("Finished before ChangeCipherSpec")
            if not sslcore.eq(msg[1], prf(h, master, "server finished", self.th(), 12)):
                fail("bad Finished from the server")
            break
        self.hsbuf = sslcore.concat([[]])

    func check_ske_sig(self, leaf, scheme, data, sig, what = "ServerKeyExchange"):
        # TLS 1.2 (RFC 5246 7.4.1.4.1): the high byte names the hash, the low byte the algorithm; an ECDSA hash is independent of the key's curve
        let ok = false
        let hid = scheme >> 8
        let alg = scheme & 255
        let hash = 256 if hid == 4 else (384 if hid == 5 else (512 if hid == 6 else 0))
        if scheme == 0xff01 and self.pver < 0x0303:
            ok = x509.verify_with(leaf, "rsa-md5sha1", 0, data, sig)
        elif scheme == 0x0203 and self.pver < 0x0303:
            ok = x509.verify_with(leaf, "ecdsa", 1, data, sig)
        elif scheme == 0x0807:
            ok = x509.verify_with(leaf, "ed25519", 0, data, sig)
        elif scheme == 0x0804 or scheme == 0x0805 or scheme == 0x0806:
            ok = x509.verify_with(leaf, "rsa-pss", 256 if scheme == 0x0804 else (384 if scheme == 0x0805 else 512), data, sig)
        elif hash != 0 and alg == 3:
            ok = x509.verify_with(leaf, "ecdsa", hash, data, sig)
        elif hash != 0 and alg == 1:
            ok = x509.verify_with(leaf, "rsa-pkcs1", hash, data, sig)
        else:
            fail("unsupported signature scheme " .. to_string(scheme))
        if not ok:
            fail("bad " .. what .. " signature")

    func parse_enc_ext(self, b):
        let o = 2
        while o + 4 <= len(b):
            let t = rd16(b, o)
            let l = rd16(b, o + 2)
            if t == 16 and l >= 4:
                let v = b.slice(o + 4, o + 4 + l)
                self.negotiated_alpn = sslcore.to_str(v.slice(3, 3 + v[2]))
            elif t == 0x39:
                self.peer_tp = b.slice(o + 4, o + 4 + l)
            elif t == 42 and self.early_offered:
                self.early_accepted = true
            elif t == 0xfe0d:
                self.ech_retry = b.slice(o + 4, o + 4 + l)
            o += 4 + l

    func parse_certs(self, b, v12 = false):
        let ctxl = 0 if v12 else b[0]
        let o = 0 if v12 else 1 + ctxl
        let total = rd24(b, o)
        o += 3
        let end = o + total
        let chain = []
        let first = true
        while o < end:
            let cl = rd24(b, o)
            let der = b.slice(o + 3, o + 3 + cl)
            o += 3 + cl
            if not v12:
                let el = rd16(b, o)
                if first and self.ocsp != nil:
                    let eo = o + 2
                    while eo + 4 <= o + 2 + el:
                        let et = rd16(b, eo)
                        let ex = rd16(b, eo + 2)
                        if et == 5 and ex >= 4 and b[eo + 4] == 1:
                            self.peer_staple = b.slice(eo + 8, eo + 8 + rd24(b, eo + 5))
                        eo += 4 + ex
                o += 2 + el
            first = false
            try:
                chain.append(x509.parse(der))
            catch e:
                fail("unreadable certificate: " .. to_string(e))
        if len(chain) == 0:
            fail("the server sent no certificate")
        if self.verify:
            if self.roots == nil:
                fail("no trusted roots were given (set roots, or verify = false)")
            let why = x509.verify_chain(chain, self.roots, self.verify_name ?? self.server_name, self.now)
            if why != nil:
                fail("certificate rejected: " .. why)
        return chain

    # the stapled OCSP response (client side, when ocsp is set): reject a revoked or invalid one; with "require", a missing one too
    func check_staple(self):
        if self.ocsp == nil or not self.verify:
            return nil
        if self.peer_staple == nil:
            if self.ocsp == "require":
                fail("certificate rejected: the server stapled no OCSP response")
            return nil
        let leaf = self.peer_chain[0]
        let issuer = nil
        for c in self.peer_chain.slice(1):
            if x509.same_bytes(c.subject, leaf.issuer) and x509.signed_by(leaf, c):
                issuer = c
                break
        if issuer == nil:
            for r in self.roots:
                if x509.same_bytes(r.subject, leaf.issuer) and x509.signed_by(leaf, r):
                    issuer = r
                    break
        if issuer == nil:
            fail("certificate rejected: no issuer to check the OCSP response against")
        let why = sslocsp.check(self.peer_staple, leaf, issuer, self.now)
        if why != nil:
            fail("certificate rejected: " .. why)

    func check_cert_verify(self, b, thash, who = "server"):
        let scheme = rd16(b, 0)
        let sl = rd16(b, 2)
        let sig = b.slice(4, 4 + sl)
        let ctx = sslcore.concat([sslcore.from_str("                                                                "), sslcore.from_str("TLS 1.3, " .. who .. " CertificateVerify"), [0], thash])
        let leaf = self.peer_chain[0]
        let ok = false
        if scheme == 0x0804:
            ok = x509.verify_with(leaf, "rsa-pss", 256, ctx, sig)
        elif scheme == 0x0805:
            ok = x509.verify_with(leaf, "rsa-pss", 384, ctx, sig)
        elif scheme == 0x0806:
            ok = x509.verify_with(leaf, "rsa-pss", 512, ctx, sig)
        elif scheme == 0x0403:
            ok = leaf.key_curve == "1.2.840.10045.3.1.7" and x509.verify_with(leaf, "ecdsa", 256, ctx, sig)
        elif scheme == 0x0503:
            ok = leaf.key_curve == "1.3.132.0.34" and x509.verify_with(leaf, "ecdsa", 384, ctx, sig)
        elif scheme == 0x0603:
            ok = leaf.key_curve == "1.3.132.0.35" and x509.verify_with(leaf, "ecdsa", 512, ctx, sig)
        elif scheme == 0x0807:
            ok = x509.verify_with(leaf, "ed25519", 0, ctx, sig)
        else:
            fail("unsupported signature scheme " .. to_string(scheme))
        if not ok:
            fail("bad CertificateVerify signature")

    # ---- the server ----
    # Everything a server needs to decide is in the ClientHello: protocol version, cipher suite, group, signature scheme, ALPN, a resumption ticket.
    # RFC 9849 7: decrypt ClientHelloOuter's payload with one of our keys; [inner message, parsed inner] or nil
    func ech_decrypt(self, msg, ch):
        let e = ch.ech
        for k in self.ech_keys:
            let cfg = sslech.parse_list(sslcore.concat([u16(len(k.config)), k.config]))
            if len(cfg) != 1 or cfg[0].id != e.id:
                continue
            let ctx = nil
            try:
                ctx = sslech.setup_receiver(e.enc, k.sk, sslech.info_for(k.config), e.kdf, e.aead)
            catch x:
                continue
            let body = msg[1]
            let zeros = []
            for i in range(len(e.payload)):
                zeros.append(0)
            let aad = sslcore.concat([body.slice(0, e.poff), zeros, body.slice(e.poff + len(e.payload))])
            let pt = sslech.open(ctx, aad, e.payload)
            if pt == nil:
                continue
            self.ech_ctx = ctx
            let inner_body = self.ech_expand(ch, pt)
            let ich = parse_ch(inner_body)
            if ich.ech == nil or ich.ech.type != 1:
                fail("the ClientHelloInner lacks the inner ECH extension")
            return [[H_CLIENT_HELLO, inner_body, hs_msg(H_CLIENT_HELLO, inner_body)], ich]
        return nil

    # the second ClientHelloOuter after a HelloRetryRequest: same HPKE context, empty enc
    func ech_decrypt2(self, msg, ch):
        let e = ch.ech
        if e == nil or e.type != 0 or len(e.enc) != 0:
            fail("the second ClientHello lacks a valid ECH extension")
        let body = msg[1]
        let zeros = []
        for i in range(len(e.payload)):
            zeros.append(0)
        let aad = sslcore.concat([body.slice(0, e.poff), zeros, body.slice(e.poff + len(e.payload))])
        let pt = sslech.open(self.ech_ctx, aad, e.payload)
        if pt == nil:
            fail("cannot decrypt the second ClientHelloInner")
        let inner_body = self.ech_expand(ch, pt)
        let ich = parse_ch(inner_body)
        if ich.ech == nil or ich.ech.type != 1:
            fail("the ClientHelloInner lacks the inner ECH extension")
        return [[H_CLIENT_HELLO, inner_body, hs_msg(H_CLIENT_HELLO, inner_body)], ich]

    # EncodedClientHelloInner -> ClientHello body: the outer session id back in, ech_outer_extensions expanded, zero padding removed
    func ech_expand(self, outer, pt):
        if len(pt) < 40 or pt[34] != 0:
            fail("bad EncodedClientHelloInner")
        let o = 35
        let csl = rd16(pt, o)
        let suites_end = o + 2 + csl
        let comp_end = suites_end + 1 + pt[suites_end]
        let el = rd16(pt, comp_end)
        let ext_end = comp_end + 2 + el
        if ext_end > len(pt):
            fail("bad EncodedClientHelloInner")
        for i in range(ext_end, len(pt)):
            if pt[i] != 0:
                fail("bad ClientHelloInner padding")
        let exts = []
        let p = comp_end + 2
        while p + 4 <= ext_end:
            let t = rd16(pt, p)
            let l = rd16(pt, p + 2)
            if p + 4 + l > ext_end:
                fail("bad ClientHelloInner extension")
            if t == 0xfd00:
                let n = pt[p + 4]
                for i in range(0, n, 2):
                    let want = rd16(pt, p + 5 + i)
                    let found = nil
                    for oe in outer.ext_list:
                        if oe[0] == want:
                            found = oe[1]
                            break
                    if found == nil or want == 0xfe0d:
                        fail("ech_outer_extensions names an extension the outer hello lacks")
                    exts.append(found)
            else:
                exts.append(pt.slice(p, p + 4 + l))
            p += 4 + l
        let eb = sslcore.concat(exts)
        return sslcore.concat([pt.slice(0, 34), vec8(outer.sid), pt.slice(o, comp_end), u16(len(eb)), eb])

    func handshake_server(self):
        let msg = self.read_hs(15000)
        if msg[0] != H_CLIENT_HELLO:
            fail("expected a ClientHello")
        let ch = nil
        try:
            ch = parse_ch(msg[1])
        catch e:
            fail("malformed ClientHello")
        if self.ech_keys != nil and ch.ech != nil and ch.ech.type == 0:
            let dec = self.ech_decrypt(msg, ch)
            if dec == nil:
                self.ech_rejected_offer = true                       # carried on with the outer hello; the retry configs go out in EncryptedExtensions
            else:
                msg = dec[0]
                ch = dec[1]
                self.ech_accepted = true
        self.peer_tp = ch.quic_tp
        if self.server_key == nil and self.ed_seed != nil:
            self.server_key = {kind: "ed25519", seed: self.ed_seed}
        let chain = self.chain
        let key = self.server_key
        if self.on_sni != nil and ch.sni != nil:
            let sel = self.on_sni(ch.sni)
            if sel != nil:
                chain = sel[0]
                key = sel[1]
        if key == nil or chain == nil:
            fail("no server key")
        self.server_name = ch.sni
        let v13 = self.versions.contains(0x0304) and ch.versions.contains(0x0304)
        if v13:
            self.server13(msg, ch, chain, key)
        elif self.pick_ver12(ch) != 0:
            self.server12(msg, ch, chain, key)
        else:
            fail("no common protocol version")

    # the TLS 1.2 or older version to run: the highest this server accepts that the client's version allows (0 for none)
    func pick_ver12(self, ch):
        for v in [0x0303, 0x0302, 0x0301]:
            if self.versions.contains(v) and ch.ver >= v and (v != 0x0303 or len(ch.versions) == 0 or ch.versions.contains(0x0303)):
                return v
        return 0

    # the ALPN protocol to answer with (nil when there is no overlap or nothing was offered)
    func pick_alpn(self, ch):
        if self.alpn == nil or len(ch.alpn) == 0:
            return nil
        for a in self.alpn:
            if ch.alpn.contains(a):
                return a
        fail("no common application protocol")

    func pick_scheme(self, key, algs, v13):
        for sc in sslkey.schemes(key, v13):
            if algs.contains(sc):
                return sc
        return nil

    # a resumption ticket we issued: {suite, psk, created, age_add, alpn, sni}; nil when it is not ours, damaged or too old
    func open_ticket(self, t):
        if self.ticket_key == nil or len(t) < 12 + 16 + 12:
            return nil
        let pt = sslcore.gcm_open(self.ticket_key, t.slice(0, 12), sslcore.from_str("sprintssl ticket 1"), t.slice(12))
        if pt == nil or len(pt) < 14 or pt[0] != 1:
            return nil
        let r = {early: false, suite: rd16(pt, 1), created: (pt[3] << 24) | (pt[4] << 16) | (pt[5] << 8) | pt[6], age_add: (pt[7] << 24) | (pt[8] << 16) | (pt[9] << 8) | pt[10], alpn: nil, sni: nil, psk: nil}
        let o = 11
        let al = pt[o]
        r.alpn = sslcore.to_str(pt.slice(o + 1, o + 1 + al)) if al > 0 else nil
        o += 1 + al
        let sl = pt[o]
        r.sni = sslcore.to_str(pt.slice(o + 1, o + 1 + sl)) if sl > 0 else nil
        o += 1 + sl
        r.psk = pt.slice(o + 1, o + 1 + pt[o])
        r.early = len(pt) > o + 1 + pt[o] and pt[o + 1 + pt[o]] == 1
        r.ctx = nil
        let co = o + 2 + pt[o]
        if co < len(pt) and co + 1 + pt[co] <= len(pt) and pt[co] > 0:
            r.ctx = pt.slice(co + 1, co + 1 + pt[co])
        if SUITES[r.suite] == nil:
            return nil
        if self.now != nil and (self.now - r.created > self.ticket_lifetime or self.now < r.created):
            return nil
        return r

    func make_ticket(self, suite, psk, age_add):
        let alpn = sslcore.from_str(self.negotiated_alpn) if self.negotiated_alpn != nil else []
        let sni = sslcore.from_str(self.server_name) if self.server_name != nil else []
        let created = self.now if self.now != nil else 0
        let pt = sslcore.concat([[1], u16(suite), u32(created), u32(age_add), vec8(alpn), vec8(sni), vec8(psk), [1 if self.max_early_data > 0 else 0], vec8(self.early_ctx if self.early_ctx != nil else [])])
        let nonce = sslcore.random(12)
        return sslcore.concat([nonce, sslcore.gcm_seal(self.ticket_key, nonce, sslcore.from_str("sprintssl ticket 1"), pt)])

    # a TLS 1.2 ticket we issued: {suite, master, ems, created, alpn, sni}; nil when it is not ours, damaged or too old
    func open_ticket12(self, t):
        if self.ticket_key == nil or len(t) < 12 + 16 + 12:
            return nil
        let pt = sslcore.gcm_open(self.ticket_key, t.slice(0, 12), sslcore.from_str("sprintssl ticket 1"), t.slice(12))
        if pt == nil or len(pt) < 62 or pt[0] != 3:
            return nil
        let r = {suite: rd16(pt, 1), created: u32v(pt.slice(3, 7)), ems: pt[7] == 1, master: pt.slice(8, 56), pver: rd16(pt, 56), alpn: nil, sni: nil}
        let o = 58
        let al = pt[o]
        r.alpn = sslcore.to_str(pt.slice(o + 1, o + 1 + al)) if al > 0 else nil
        o += 1 + al
        let sl = pt[o]
        r.sni = sslcore.to_str(pt.slice(o + 1, o + 1 + sl)) if sl > 0 else nil
        if SUITES[r.suite] == nil or SUITES[r.suite].v12 != true:
            return nil
        if self.now != nil and (self.now - r.created > self.ticket_lifetime or self.now < r.created):
            return nil
        return r

    func make_ticket12(self, suite, master, ems):
        let alpn = sslcore.from_str(self.negotiated_alpn) if self.negotiated_alpn != nil else []
        let sni = sslcore.from_str(self.server_name) if self.server_name != nil else []
        let created = self.now if self.now != nil else 0
        let pt = sslcore.concat([[3], u16(suite), u32(created), [1 if ems else 0], master, u16(self.pver), vec8(alpn), vec8(sni)])
        let nonce = sslcore.random(12)
        return sslcore.concat([nonce, sslcore.gcm_seal(self.ticket_key, nonce, sslcore.from_str("sprintssl ticket 1"), pt)])

    func server13(self, msg, ch, chain, key):
        # cipher suite: our order among what the client offers
        let cs = 0
        for s in self.server_suites:
            if SUITES[s] != nil and SUITES[s].v12 != true and ch.suites.contains(s):
                cs = s
                break
        if cs == 0:
            fail("no common cipher suite")
        # a ticket we issued decides the suite: the PSK is bound to its hash
        let tk = nil
        let tk_index = 0
        let psk_ok = ch.psk and ch.psk_dhe and self.ticket_key != nil
        if psk_ok:
            for i in range(len(ch.psk_ids)):
                let t = self.open_ticket(ch.psk_ids[i][0])
                if t != nil and ch.suites.contains(t.suite) and SUITES[t.suite].v12 != true and (self.now == nil or ((ch.psk_ids[i][1] - t.age_add) & 0xffffffff) <= self.ticket_lifetime * 1000 + 10000) and (t.sni == nil or t.sni == ch.sni):
                    tk = t
                    tk_index = i
                    cs = t.suite
                    break
        self.suite = SUITES[cs]
        let h = self.suite.hash
        let hl = 32 if h == 256 else 48
        let group = nil
        let share = nil
        for g in self.groups:
            for s in ch.shares:
                if s[0] == g:
                    group = g
                    share = s[1]
                    break
            if group != nil:
                break
        let first_early = ch.early
        let transcript = [msg[2]]
        let prefix = []
        if group == nil:
            let want = nil
            for g in self.groups:
                if ch.groups.contains(g):
                    want = g
                    break
            if want == nil:
                fail("no common key exchange group")
            let hrr_exts = [ext(43, u16(0x0304)), ext(51, u16(want))]
            if self.ech_accepted:
                let z8 = []
                for i in range(8):
                    z8.append(0)
                let hrr0 = hs_msg(H_SERVER_HELLO, sslcore.concat([[3, 3], sslcore.unhex(HRR_RANDOM), vec8(ch.sid), u16(cs), [0], vec16(sslcore.concat([sslcore.concat(hrr_exts), ext(0xfe0d, z8)]))]))
                let sec = sslcore.hkdf_extract(h, [], ch.random)
                hrr_exts.append(ext(0xfe0d, expand_label(h, sec, "hrr ech accept confirmation", sslcore.hash(h, sslcore.concat([[254, 0, 0, hl], sslcore.hash(h, msg[2]), hrr0])), 8)))
            let hrr = hs_msg(H_SERVER_HELLO, sslcore.concat([[3, 3], sslcore.unhex(HRR_RANDOM), vec8(ch.sid), u16(cs), [0], vec16(sslcore.concat(hrr_exts))]))
            prefix = [sslcore.concat([[254, 0, 0, hl], sslcore.hash(h, msg[2])]), hrr]
            self.send_record(T_HS, hrr)
            self.send_plain(T_CCS, [1])
            let msg2 = self.read_hs(15000)
            if msg2[0] != H_CLIENT_HELLO:
                fail("expected the second ClientHello")
            let ch2 = nil
            try:
                ch2 = parse_ch(msg2[1])
            catch e:
                fail("malformed ClientHello")
            if self.ech_accepted:
                let d2 = self.ech_decrypt2(msg2, ch2)
                msg2 = d2[0]
                ch2 = d2[1]
            if not sslcore.eq(ch2.random, ch.random) or not ch2.suites.contains(cs) or len(ch2.shares) != 1 or ch2.shares[0][0] != want:
                fail("the second ClientHello does not answer the HelloRetryRequest")
            group = want
            share = ch2.shares[0][1]
            ch = ch2
            msg = msg2
            transcript = [prefix[0], hrr, msg2[2]]
            # a ticket found in the first ClientHello must be presented again, with a fresh binder
            tk = nil
            if ch.psk and ch.psk_dhe and self.ticket_key != nil:
                for i in range(len(ch.psk_ids)):
                    let t = self.open_ticket(ch.psk_ids[i][0])
                    if t != nil and t.suite == cs:
                        tk = t
                        tk_index = i
                        break
        # the pre-shared key: check its binder over the ClientHello up to the binders (RFC 8446 4.2.11.2)
        let psk = nil
        if tk != nil:
            let early0 = sslcore.hkdf_extract(h, [], tk.psk)
            let bk = expand_label(h, early0, "res binder", sslcore.hash(h, []), hl)
            let fk = expand_label(h, bk, "finished", [], hl)
            let parts = []
            for p in prefix:
                parts.append(p)
            parts.append(msg[2].slice(0, 4 + ch.binders_off))
            let expect = sslcore.hmac(h, fk, sslcore.hash(h, sslcore.concat(parts)))
            if tk_index >= len(ch.psk_binders) or not sslcore.eq(expect, ch.psk_binders[tk_index]):
                fail("bad PSK binder")
            psk = tk.psk
            self.resumed = true
        let accept_early = false
        let alpn_now = self.pick_alpn(ch)
        let ctx_ok = self.quic == nil or (tk != nil and tk.ctx != nil and self.early_ctx != nil and sslcore.eq(tk.ctx, self.early_ctx))
        if psk != nil and ch.early and len(prefix) == 0 and tk_index == 0 and tk.early and self.max_early_data > 0 and self.early_replay != nil and tk.alpn == alpn_now and ctx_ok:
            let rkey = sslcore.hex(ch.psk_binders[tk_index])
            if self.early_replay[rkey] == nil:
                self.early_replay[rkey] = true
                accept_early = true
        if first_early and not accept_early and self.quic == nil:
            self.skip_early = true                     # the client sent early data we cannot read: skip those records
        # the signature scheme (only needed for a full handshake)
        let scheme = nil
        if psk == nil:
            scheme = self.pick_scheme(key, ch.sigalgs, true)
            if scheme == nil:
                fail("the client accepts no signature scheme that matches the server key")
        self.negotiated_alpn = self.pick_alpn(ch)
        if psk != nil and tk.alpn != self.negotiated_alpn:
            fail("the ALPN protocol changed on resumption")
        # key exchange
        self.kx_group = group
        let shared = nil
        let pub = nil
        if group == 0x11ec:
            if len(share) != 1216:
                fail("bad key share")
            let enc = sslcore.mlkem_encaps(share.slice(0, 1184), sslcore.random(32))
            if enc == nil:
                fail("bad key share")
            let xpriv = sslcore.random(32)
            let xs = sslcore.x25519(xpriv, share.slice(1184))
            if xs == nil:
                fail("bad key share")
            shared = sslcore.concat([enc.slice(1088), xs])
            pub = sslcore.concat([enc.slice(0, 1088), sslcore.x25519_base(xpriv)])
        elif group == 29:
            if len(share) != 32:
                fail("bad key share")
            let priv = sslcore.random(32)
            pub = sslcore.x25519_base(priv)
            shared = sslcore.x25519(priv, share)
        else:
            let curve = curve_of(group)
            let priv = sslcore.random((curve + 7) // 8)
            pub = sslcore.ec_pub(curve, priv)
            shared = sslcore.ecdh(curve, share, priv)
        if shared == nil or pub == nil:
            fail("bad key share")
        let sh_exts = [ext(43, u16(0x0304)), ext(51, sslcore.concat([u16(group), vec16(pub)]))]
        if psk != nil:
            sh_exts.append(ext(41, u16(tk_index)))
        let srnd = sslcore.random(32)
        let sh = nil
        if self.ech_accepted:
            let z8 = []
            for i in range(8):
                z8.append(0)
            let sh0 = hs_msg(H_SERVER_HELLO, sslcore.concat([[3, 3], srnd.slice(0, 24), z8, vec8(ch.sid), u16(cs), [0], vec16(sslcore.concat(sh_exts))]))
            let sec = sslcore.hkdf_extract(h, [], ch.random)
            let conf = expand_label(h, sec, "ech accept confirmation", sslcore.hash(h, sslcore.concat([sslcore.concat(transcript), sh0])), 8)
            sh = hs_msg(H_SERVER_HELLO, sslcore.concat([[3, 3], srnd.slice(0, 24), conf, vec8(ch.sid), u16(cs), [0], vec16(sslcore.concat(sh_exts))]))
        else:
            sh = hs_msg(H_SERVER_HELLO, sslcore.concat([[3, 3], srnd, vec8(ch.sid), u16(cs), [0], vec16(sslcore.concat(sh_exts))]))
        self.transcript = transcript
        self.transcript.append(sh)
        self.send_record(T_HS, sh)
        if len(prefix) == 0:
            self.send_plain(T_CCS, [1])
        let zeros = []
        for i in range(hl):
            zeros.append(0)
        let early = sslcore.hkdf_extract(h, [], psk if psk != nil else zeros)
        let empty_hash = sslcore.hash(h, [])
        let hs = sslcore.hkdf_extract(h, expand_label(h, early, "derived", empty_hash, hl), shared)
        let t1 = self.th()
        let c_hs = expand_label(h, hs, "c hs traffic", t1, hl)
        let s_hs = expand_label(h, hs, "s hs traffic", t1, hl)
        self.set_dir(self.wr, s_hs)
        let ee_exts = []
        if accept_early:
            ee_exts.append(ext(42, []))
        if self.ech_rejected_offer:
            let cs_list = []
            for k in self.ech_keys:
                cs_list.append(k.config)
            ee_exts.append(ext(0xfe0d, sslech.make_list(cs_list)))
        if self.negotiated_alpn != nil:
            let an = sslcore.from_str(self.negotiated_alpn)
            ee_exts.append(ext(16, vec16(vec8(an))))
        if self.quic_tp != nil:
            ee_exts.append(ext(0x39, self.quic_tp))
        let ee = hs_msg(H_ENC_EXT, vec16(sslcore.concat(ee_exts)))
        self.send_record(T_HS, ee)
        self.transcript.append(ee)
        let asked = self.client_auth != "none" and psk == nil
        if asked:
            let cr = hs_msg(H_CERT_REQ, sslcore.concat([vec8([]), vec16(ext(13, vec16(sslcore.concat([u16(0x0807), u16(0x0403), u16(0x0503), u16(0x0603), u16(0x0804), u16(0x0805), u16(0x0806)]))))]))
            self.send_record(T_HS, cr)
            self.transcript.append(cr)
        if psk == nil:
            let entries = []
            let first = true
            for der in chain:
                let xs = []
                if first and self.ocsp_staple != nil and ch.status_request:
                    xs.append(ext(5, sslcore.concat([[1], u24(len(self.ocsp_staple)), self.ocsp_staple])))
                first = false
                entries.append(sslcore.concat([vec24(der), vec16(sslcore.concat(xs))]))
            let cert = hs_msg(H_CERT, sslcore.concat([vec8([]), vec24(sslcore.concat(entries))]))
            if self.cert_compress:
                for alg in (self.cert_send_algs if len(self.cert_send_algs) > 0 else ch.cert_algs):     # by default the client's order is its preference
                    if not ch.cert_algs.contains(alg):
                        continue
                    let z = nil
                    if alg == 1:
                        z = sslcore.deflate(cert.slice(4))
                    elif alg == 2:
                        z = sslcore.brotli_encode(cert.slice(4))
                    elif alg == 3:
                        z = sslcore.zstd_encode(cert.slice(4))
                    if z != nil and len(z) + 12 < len(cert) - 4:
                        cert = hs_msg(H_COMP_CERT, sslcore.concat([u16(alg), u24(len(cert) - 4), vec24(z)]))
                        self.cert_was_compressed = true
                        self.cert_alg_used = alg
                        break
            self.send_record(T_HS, cert)
            self.transcript.append(cert)
            let ctx = sslcore.concat([sslcore.from_str("                                                                "), sslcore.from_str("TLS 1.3, server CertificateVerify"), [0], self.th()])
            let cv = hs_msg(H_CERT_VERIFY, sslcore.concat([u16(scheme), vec16(sslkey.sign(key, scheme, ctx))]))
            self.send_record(T_HS, cv)
            self.transcript.append(cv)
        let fin = hs_msg(H_FINISHED, self.fin_data(s_hs, self.th()))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        let th_sf = self.th()
        let master = sslcore.hkdf_extract(h, expand_label(h, hs, "derived", empty_hash, hl), zeros)
        if accept_early and self.quic != nil:
            self.early_dir({hash: h, psk: psk, suite: self.suite}, msg[2])
            self.quic.on_early_keys(true, self.early_secret, self.suite)
            self.early_accepted = true
        elif accept_early:
            let ed = self.early_dir({hash: h, psk: psk, suite: self.suite}, msg[2])
            self.rd = ed
            self.early_received = sslcore.concat([[]])
            let got_end = false
            while not got_end:
                let rr = self.read_record(15000)
                if rr == nil:
                    fail("timed out waiting for EndOfEarlyData")
                if rr[0] == T_CCS:
                    continue
                if rr[0] == T_APP:
                    if len(self.early_received) + len(rr[1]) > self.max_early_data:
                        fail("too much early data")
                    self.early_received = sslcore.concat([self.early_received, rr[1]])
                elif rr[0] == T_HS:
                    if len(rr[1]) != 4 or rr[1][0] != 5:
                        fail("expected EndOfEarlyData")
                    self.transcript.append(rr[1])
                    got_end = true
                else:
                    fail("unexpected record while reading early data")
            self.early_accepted = true
            self.rd = Dir()
        self.set_dir(self.rd, c_hs)
        # the client's flight: [Certificate, CertificateVerify], Finished
        let m2 = self.read_hs(15000)
        if asked:
            if m2[0] != H_CERT:
                fail("expected the client's Certificate")
            self.transcript.append(m2[2])
            let cb = m2[1]
            let cl = self.parse_client_certs13(cb)
            if len(cl) == 0:
                if self.client_auth == "require":
                    fail("the client sent no certificate")
                m2 = self.read_hs(15000)
            else:
                self.peer_chain = cl
                let th_cert = self.th()
                m2 = self.read_hs(15000)
                if m2[0] != H_CERT_VERIFY:
                    fail("expected the client's CertificateVerify")
                self.check_cert_verify(m2[1], th_cert, "client")
                self.transcript.append(m2[2])
                m2 = self.read_hs(15000)
        if m2[0] != H_FINISHED:
            fail("expected the client's Finished")
        if not sslcore.eq(m2[1], self.fin_data(c_hs, self.th())):
            fail("bad Finished from the client")
        self.skip_early = false
        self.transcript.append(m2[2])
        self.secret_w = expand_label(h, master, "s ap traffic", th_sf, hl)
        self.secret_r = expand_label(h, master, "c ap traffic", th_sf, hl)
        self.set_dir(self.wr, self.secret_w)
        self.set_dir(self.rd, self.secret_r)
        self.hsbuf = sslcore.concat([[]])
        self.exp_master = expand_label(h, master, "exp master", th_sf, hl)
        self.log_secret("CLIENT_HANDSHAKE_TRAFFIC_SECRET", ch.random, c_hs)
        self.log_secret("SERVER_HANDSHAKE_TRAFFIC_SECRET", ch.random, s_hs)
        self.log_secret("CLIENT_TRAFFIC_SECRET_0", ch.random, self.secret_r)
        self.log_secret("SERVER_TRAFFIC_SECRET_0", ch.random, self.secret_w)
        self.log_secret("EXPORTER_SECRET", ch.random, self.exp_master)
        # resumption tickets
        self.res_master = expand_label(h, master, "res master", self.th(), hl)
        if self.ticket_key != nil and ch.psk_dhe:
            for i in range(self.ticket_count):
                let nonce = sslcore.random(8)
                let age_add = u32v(sslcore.random(4))
                let tpsk = expand_label(h, self.res_master, "resumption", nonce, hl)
                let body = sslcore.concat([u32(self.ticket_lifetime), u32(age_add), vec8(nonce), vec16(self.make_ticket(cs, tpsk, age_add)), vec16(ext(42, u32(self.max_early_data)) if self.max_early_data > 0 else [])])
                self.send_record(T_HS, hs_msg(H_NEW_TICKET, body))

    func parse_client_certs13(self, b):
        let o = 1 + b[0]
        let total = rd24(b, o)
        o += 3
        let end = o + total
        let der_list = []
        while o < end:
            let cl = rd24(b, o)
            der_list.append(b.slice(o + 3, o + 3 + cl))
            o += 3 + cl
            o += 2 + rd16(b, o)
        return self.check_client_chain(der_list)

    # parse and validate the client's certificate chain (a list of DER); [] when it sent none
    func check_client_chain(self, der_list):
        if len(der_list) == 0:
            return []
        let chain = []
        for der in der_list:
            try:
                chain.append(x509.parse(der))
            catch e:
                fail("unreadable client certificate: " .. to_string(e))
        if self.client_roots == nil:
            fail("client certificates are requested but no client_roots were set")
        let why = x509.verify_chain(chain, self.client_roots, nil, self.now, "client")
        if why != nil:
            fail("client certificate rejected: " .. why)
        return chain

    func server12(self, msg, ch, chain, key):
        self.v12 = true
        let pv = self.pick_ver12(ch)
        self.pver = pv
        self.rminor = pv & 255
        let kx = "rsa" if key.kind == "rsa" else "ec"
        let cs = 0
        for s in self.server_suites:
            if SUITES[s] != nil and SUITES[s].v12 == true and SUITES[s].kx == kx and ch.suites.contains(s) and (pv >= 0x0303 or SUITES[s].aead == "cbc"):
                cs = s
                break
        if cs == 0:
            fail("no common cipher suite")
        self.suite = SUITES[cs]
        let h = self.ph()
        let group = nil
        for g in self.groups:
            if g != 0x11ec and (ch.groups.contains(g) or (len(ch.groups) == 0 and g == 23)):
                group = g
                break
        if group == nil:
            fail("no common key exchange group")
        let scheme = nil
        if pv < 0x0303:
            scheme = sslkey.legacy_scheme(key)           # TLS 1.0/1.1 signs with MD5 || SHA-1 (RSA) or SHA-1 (ECDSA) and says nothing about it
            if scheme == nil:
                fail("this key cannot sign for TLS 1.0/1.1")
        else:
            let algs = ch.sigalgs
            if len(algs) == 0:
                algs = [0x0401, 0x0403]                    # RFC 5246 7.4.1.4.1: SHA-1 is the default, which we do not sign with; SHA-256 is the closest
            scheme = self.pick_scheme(key, algs, false)
            if scheme == nil:
                fail("the client accepts no signature scheme that matches the server key")
        self.negotiated_alpn = self.pick_alpn(ch)
        let srnd = sslcore.random(32)
        if pv < 0x0303 and (self.versions.contains(0x0303) or self.versions.contains(0x0304)):
            srnd = sslcore.concat([srnd.slice(0, 24), sslcore.unhex(DOWNGRADE_11)])
        elif self.versions.contains(0x0304):
            srnd = sslcore.concat([srnd.slice(0, 24), sslcore.unhex(DOWNGRADE_12)])
        # a ticket we issued earlier: abbreviated handshake (RFC 5077)
        let rt = nil
        if ch.ticket_ext and ch.ticket != nil and len(ch.ticket) > 0 and len(ch.sid) > 0 and self.ticket_key != nil:
            rt = self.open_ticket12(ch.ticket)
            if rt != nil and (rt.pver != pv or not ch.suites.contains(rt.suite) or rt.ems != ch.ems or rt.alpn != self.negotiated_alpn or (rt.sni != nil and rt.sni != ch.sni)):
                rt = nil
        if rt != nil:
            self.server12_resume(msg, ch, rt, srnd)
            return nil
        let exts = []
        let tickets_ok = ch.ticket_ext and self.ticket_key != nil
        if tickets_ok:
            exts.append(ext(35, []))
        if ch.reneg:
            exts.append(ext(0xff01, vec8([])))
        if ch.ems:
            exts.append(ext(23, []))
        if ch.status_request and self.ocsp_staple != nil:
            exts.append(ext(5, []))
        if ch.ec_formats:
            exts.append(ext(11, vec8([0])))
        if self.negotiated_alpn != nil:
            exts.append(ext(16, vec16(vec8(sslcore.from_str(self.negotiated_alpn)))))
        let sh = hs_msg(H_SERVER_HELLO, sslcore.concat([[3, pv & 255], srnd, vec8([]), u16(cs), [0], vec16(sslcore.concat(exts))]))
        self.transcript = [msg[2], sh]
        self.send_record(T_HS, sh)
        let entries = []
        for der in chain:
            entries.append(vec24(der))
        let cert = hs_msg(H_CERT, vec24(sslcore.concat(entries)))
        self.send_record(T_HS, cert)
        self.transcript.append(cert)
        if ch.status_request and self.ocsp_staple != nil:
            let cstat = hs_msg(22, sslcore.concat([[1], u24(len(self.ocsp_staple)), self.ocsp_staple]))
            self.send_record(T_HS, cstat)
            self.transcript.append(cstat)
        # ServerKeyExchange: an ephemeral key, signed together with both randoms
        let pub = nil
        let priv = nil
        if group == 29:
            priv = sslcore.random(32)
            pub = sslcore.x25519_base(priv)
        else:
            let curve = curve_of(group)
            priv = sslcore.random((curve + 7) // 8)
            pub = sslcore.ec_pub(curve, priv)
        if pub == nil:
            fail("could not make a key share")
        let params = sslcore.concat([[3], u16(group), vec8(pub)])
        let sig = sslkey.sign(key, scheme, sslcore.concat([ch.random, srnd, params]))
        let ske = hs_msg(H_SERVER_KEY_EXCHANGE, sslcore.concat([params, vec16(sig)]) if pv < 0x0303 else sslcore.concat([params, u16(scheme), vec16(sig)]))
        self.send_record(T_HS, ske)
        self.transcript.append(ske)
        let asked = self.client_auth != "none"
        if asked:
            let cr = hs_msg(H_CERT_REQ, sslcore.concat([vec8([64, 1, 80]), vec16(sslcore.concat([u16(0x0807), u16(0x0403), u16(0x0503), u16(0x0603), u16(0x0804), u16(0x0805), u16(0x0806), u16(0x0401), u16(0x0501), u16(0x0601)])), vec16([])]))
            if pv < 0x0303:
                cr = hs_msg(H_CERT_REQ, sslcore.concat([vec8([1, 64]), vec16([])]))      # no signature_algorithms field before TLS 1.2
            self.send_record(T_HS, cr)
            self.transcript.append(cr)
        let done = hs_msg(H_SERVER_HELLO_DONE, [])
        self.send_record(T_HS, done)
        self.transcript.append(done)
        # the client's flight
        let m = self.read_hs(15000)
        let signing = false
        if asked:
            if m[0] != H_CERT:
                fail("expected the client's Certificate")
            self.transcript.append(m[2])
            let der_list = []
            let cb = m[1]
            let o = 3
            let end = 3 + rd24(cb, 0)
            while o < end:
                let cl = rd24(cb, o)
                der_list.append(cb.slice(o + 3, o + 3 + cl))
                o += 3 + cl
            let cc = self.check_client_chain(der_list)
            if len(cc) == 0 and self.client_auth == "require":
                fail("the client sent no certificate")
            if len(cc) > 0:
                self.peer_chain = cc
                signing = true
            m = self.read_hs(15000)
        if m[0] != H_CLIENT_KEY_EXCHANGE:
            fail("expected ClientKeyExchange")
        self.transcript.append(m[2])
        let cke = m[1]
        if len(cke) < 2 or cke[0] != len(cke) - 1:
            fail("bad ClientKeyExchange")
        let peer = cke.slice(1)
        let pre = nil
        if group == 29:
            if len(peer) != 32:
                fail("bad key share")
            pre = sslcore.x25519(priv, peer)
        else:
            pre = sslcore.ecdh(curve_of(group), peer, priv)
        if pre == nil:
            fail("bad key share")
        let sess_hash = self.th()
        if signing:
            m = self.read_hs(15000)
            if m[0] != H_CERT_VERIFY:
                fail("expected the client's CertificateVerify")
            let cvb = m[1]
            if pv < 0x0303:
                let lf = self.peer_chain[0]
                if len(cvb) < 2 or 2 + rd16(cvb, 0) != len(cvb):
                    fail("bad CertificateVerify")
                self.check_ske_sig(lf, 0xff01 if lf.key_alg == "1.2.840.113549.1.1.1" else 0x0203, sslcore.concat(self.transcript), cvb.slice(2), "CertificateVerify")
            else:
                self.check_ske_sig(self.peer_chain[0], rd16(cvb, 0), sslcore.concat(self.transcript), cvb.slice(4, 4 + rd16(cvb, 2)), "CertificateVerify")
            self.transcript.append(m[2])
        let master = nil
        if ch.ems:
            master = prf(h, pre, "extended master secret", sess_hash, 48)
        else:
            master = prf(h, pre, "master secret", sslcore.concat([ch.random, srnd]), 48)
        self.master12 = master
        self.cr12 = ch.random
        self.sr12 = srnd
        self.log_secret("CLIENT_RANDOM", ch.random, master)
        self.keys12(master, ch.random, srnd, false)
        m = self.read_hs(15000)
        if m[0] != H_FINISHED:
            fail("expected the client's Finished")
        if not self.rd.on:
            fail("Finished before ChangeCipherSpec")
        if not sslcore.eq(m[1], prf(h, master, "client finished", self.th(), 12)):
            fail("bad Finished from the client")
        self.transcript.append(m[2])
        if tickets_ok:
            let nt = hs_msg(H_NEW_TICKET, sslcore.concat([u32(self.ticket_lifetime), vec16(self.make_ticket12(cs, master, ch.ems))]))
            self.send_record(T_HS, nt)
            self.transcript.append(nt)
        self.send_plain(T_CCS, [1])
        self.wr.on = true
        let fin = hs_msg(H_FINISHED, prf(h, master, "server finished", self.th(), 12))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        self.hsbuf = sslcore.concat([[]])

    # the abbreviated TLS 1.2 handshake of a resumed session: ServerHello, ChangeCipherSpec, Finished; then the client's
    func server12_resume(self, msg, ch, rt, srnd):
        self.suite = SUITES[rt.suite]
        self.resumed = true
        let h = self.ph()
        let exts = []
        if ch.reneg:
            exts.append(ext(0xff01, vec8([])))
        if ch.ems:
            exts.append(ext(23, []))
        if self.negotiated_alpn != nil:
            exts.append(ext(16, vec16(vec8(sslcore.from_str(self.negotiated_alpn)))))
        let sh = hs_msg(H_SERVER_HELLO, sslcore.concat([[rt.pver >> 8, rt.pver & 255], srnd, vec8(ch.sid), u16(rt.suite), [0], vec16(sslcore.concat(exts))]))
        self.transcript = [msg[2], sh]
        self.send_record(T_HS, sh)
        let master = rt.master
        self.master12 = master
        self.cr12 = ch.random
        self.sr12 = srnd
        self.log_secret("CLIENT_RANDOM", ch.random, master)
        self.keys12(master, ch.random, srnd, false)
        self.send_plain(T_CCS, [1])
        self.wr.on = true
        let fin = hs_msg(H_FINISHED, prf(h, master, "server finished", self.th(), 12))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        let m = self.read_hs(15000)
        if m[0] != H_FINISHED or not self.rd.on:
            fail("expected the client's Finished")
        if not sslcore.eq(m[1], prf(h, master, "client finished", self.th(), 12)):
            fail("bad Finished from the client")
        self.transcript.append(m[2])
        self.hsbuf = sslcore.concat([[]])

    # ---- application data ----
    func write(self, data):
        let o = 0
        while o < len(data):
            let n = len(data) - o
            if n > 16384:
                n = 16384
            self.send_record(T_APP, data if n == len(data) else data.slice(o, o + n))
            o += n
        return len(data)

    # up to max bytes; empty when the peer closed; nil when nothing came within ms
    func read(self, max, ms):
        let junk = 0                      # records in a row that carried no application data
        while len(self.app) == 0:
            if self.eof:
                return sslcore.concat([[]])
            let r = self.read_record(ms)
            if r == nil:
                return nil
            junk += 1
            if junk > 64:
                fail("too many records without application data")      # empty records, KeyUpdate floods: bound the work per call
            if r[0] == T_APP:
                self.app = r[1]
            elif r[0] == T_ALERT:
                self.on_alert(r[1])
            elif r[0] == T_HS:
                self.post_handshake(r[1])
            elif r[0] == T_CCS:
                continue
            else:
                fail("unexpected record type")
        let n = max if max < len(self.app) else len(self.app)
        if n == len(self.app):
            let all = self.app
            self.app = EMPTY
            return all
        let out = self.app.slice(0, n)
        self.app = self.app.slice(n)
        return out

    func post_handshake(self, b):
        if self.v12:
            return nil               # a HelloRequest: renegotiation is not supported, so it is ignored
        let o = 0
        while o + 4 <= len(b):
            let t = b[o]
            let l = rd24(b, o + 1)
            if t == H_NEW_TICKET and self.role == "client" and self.res_master != nil and o + 4 + l <= len(b):
                self.take_ticket(b.slice(o + 4, o + 4 + l))
            if t == H_KEY_UPDATE:
                let h = self.suite.hash
                let hl = 32 if h == 256 else 48
                self.secret_r = expand_label(h, self.secret_r, "traffic upd", [], hl)
                self.set_dir(self.rd, self.secret_r)
                if o + 5 <= len(b) and b[o + 4] == 1:
                    self.send_record(T_HS, hs_msg(H_KEY_UPDATE, [0]))
                    self.secret_w = expand_label(h, self.secret_w, "traffic upd", [], hl)
                    self.set_dir(self.wr, self.secret_w)
            o += 4 + l

    # sign `data` with the client key using a scheme the server accepts (algs: its list); returns [scheme, signature] or nil
    func client_sign(self, data, algs):
        return self.sign_with(self.client_key, data, algs)

    func sign_with(self, k, data, algs):
        if k == nil:
            return nil
        for sc in sslkey.schemes(k, not self.v12):
            if algs == nil or algs.contains(sc):
                return [sc, sslkey.sign(k, sc, data)]
        return nil

    # a TLS 1.2 NewSessionTicket (RFC 5077): lifetime, ticket
    func take_ticket12(self, b, master, ems):
        if len(b) < 6:
            return nil
        let tl = rd16(b, 4)
        if tl == 0 or 6 + tl > len(b):
            return nil
        self.tickets.append({v12: true, pver: self.pver, ticket: b.slice(6, 6 + tl), master: master, suite: self.suite, ems: ems, lifetime: (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3],
                             received: self.now, server_name: self.server_name, alpn: self.negotiated_alpn})

    # NewSessionTicket (RFC 8446 4.6.1): keep the PSK it offers; unusable tickets are dropped silently
    func take_ticket(self, b):
        if len(b) < 13:
            return nil
        let lifetime = (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]
        let age_add = (b[4] << 24) | (b[5] << 16) | (b[6] << 8) | b[7]
        let nl = b[8]
        if 9 + nl + 2 > len(b):
            return nil
        let nonce = b.slice(9, 9 + nl)
        let tl = rd16(b, 9 + nl)
        if tl == 0 or 11 + nl + tl > len(b):
            return nil
        let h = self.suite.hash
        let hl = 32 if h == 256 else 48
        let max_early = 0
        let eo = 11 + nl + tl
        if eo + 2 <= len(b):
            let end = eo + 2 + rd16(b, eo)
            eo += 2
            while eo + 4 <= end and end <= len(b):
                if rd16(b, eo) == 42 and rd16(b, eo + 2) == 4:
                    max_early = (b[eo + 4] << 24) | (b[eo + 5] << 16) | (b[eo + 6] << 8) | b[eo + 7]
                eo += 4 + rd16(b, eo + 2)
        self.tickets.append({ticket: b.slice(11 + nl, 11 + nl + tl), psk: expand_label(h, self.res_master, "resumption", nonce, hl), age_add: age_add,
                             lifetime: lifetime, hash: h, received: self.now, server_name: self.server_name, alpn: self.negotiated_alpn, suite: self.suite, max_early: max_early, quic_tp: self.peer_tp})

    # NSS key log line (SSLKEYLOGFILE format) for the secrets of this connection; a no-op without a keylog callback
    func log_secret(self, label, cr, secret):
        if self.keylog != nil:
            self.keylog(label .. " " .. sslcore.hex(cr) .. " " .. sslcore.hex(secret))

    # RFC 5705 / RFC 8446 7.5: keying material that both ends derive from the session (for channel binding and protocols layered on TLS)
    func export_keying_material(self, label, context, n):
        if self.v12:
            if self.master12 == nil:
                fail("no keying material yet")
            let seed = sslcore.concat([self.cr12, self.sr12])
            if context != nil:
                seed = sslcore.concat([seed, u16(len(context)), context])
            return prf(self.ph(), self.master12, label, seed, n)
        if self.exp_master == nil:
            fail("no keying material yet")
        let h = self.suite.hash
        let hl = 32 if h == 256 else 48
        let es = expand_label(h, self.exp_master, label, sslcore.hash(h, []), hl)
        return expand_label(h, es, "exporter", sslcore.hash(h, context if context != nil else []), n)

    func version_name(self):
        if self.v12:
            return "TLS 1.0" if self.pver == 0x0301 else ("TLS 1.1" if self.pver == 0x0302 else "TLS 1.2")
        return "TLS 1.3"

    # ask the peer to update its sending keys too (RFC 8446 4.6.3) and rotate ours
    func key_update(self):
        if self.v12:
            fail("KeyUpdate does not exist in TLS 1.2")
        let h = self.suite.hash
        let hl = 32 if h == 256 else 48
        self.send_record(T_HS, hs_msg(H_KEY_UPDATE, [1]))
        self.secret_w = expand_label(h, self.secret_w, "traffic upd", [], hl)
        self.set_dir(self.wr, self.secret_w)

    func close(self):
        if not self.sent_alert:
            self.sent_alert = true
            try:
                self.send_record(T_ALERT, [1, 0])
            catch e:
                pass
