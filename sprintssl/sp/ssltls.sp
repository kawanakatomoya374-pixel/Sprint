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
    0xcca8: {name: "TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256", hash: 256, klen: 32, aead: "chacha", v12: true, kx: "rsa"}
}
const H_SERVER_KEY_EXCHANGE = 12
const H_SERVER_HELLO_DONE = 14
const H_CLIENT_KEY_EXCHANGE = 16
const DOWNGRADE_12 = "444f574e47524401"
const T_CCS = 20
const T_ALERT = 21
const T_HS = 22
const T_APP = 23
const H_CLIENT_HELLO = 1
const H_SERVER_HELLO = 2
const H_NEW_TICKET = 4
const H_ENC_EXT = 8
const H_CERT = 11
const H_CERT_REQ = 13
const H_CERT_VERIFY = 15
const H_FINISHED = 20
const H_KEY_UPDATE = 24
const HRR_RANDOM = "cf21ad74e59a6111be1d8c021e65b891c2a211167abb8c5e079e09e2c8a8339c"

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

# a traffic direction: key, iv, sequence number
class Dir:
    let key = nil
    let iv = nil
    let seq = 0
    let aead = "gcm"
    let on = false
    let pending = false          # TLS 1.2: keys are ready, switched on by the peer's ChangeCipherSpec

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
    let v12 = false              # the connection runs TLS 1.2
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
    let server_key = nil         # {kind: "ed25519", seed} or {kind: "ecdsa", curve: 256 | 384, priv}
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
    let negotiated_alpn = nil
    func init(self, role, io):
        self.role = role
        self.io = io
        self.rd = Dir()
        self.wr = Dir()
        self.inbuf = sslcore.concat([[]])
        self.hsbuf = sslcore.concat([[]])
        self.transcript = []
        self.tickets = []
        self.app = []

    # ---- records ----
    func send_plain(self, type, body):
        self.io.send(sslcore.concat([[type, 3, 3], u16(len(body)), body]))

    func send_record(self, type, body):
        if not self.wr.on:
            self.send_plain(type, body)
            return nil
        if self.v12:
            let seq = self.wr.seq
            self.wr.seq += 1
            let sb = seq8(seq)
            let aad = sslcore.concat([sb, [type, 3, 3], u16(len(body))])
            let payload = nil
            if self.wr.aead == "gcm":
                payload = sslcore.concat([sb, sslcore.gcm_seal(self.wr.key, sslcore.concat([self.wr.iv, sb]), aad, body)])
            else:
                payload = sslcore.chacha_seal(self.wr.key, xor_seq(self.wr.iv, seq), aad, body)
            self.io.send(sslcore.concat([[type, 3, 3], u16(len(payload)), payload]))
            return nil
        let inner = sslcore.concat([body, [type]])
        let n = len(inner) + 16
        let hdr = [23, 3, 3, (n >> 8) & 255, n & 255]
        let nonce = xor_seq(self.wr.iv, self.wr.seq)
        self.wr.seq += 1
        let ct = nil
        if self.wr.aead == "gcm":
            ct = sslcore.gcm_seal(self.wr.key, nonce, hdr, inner)
        else:
            ct = sslcore.chacha_seal(self.wr.key, nonce, hdr, inner)
        self.io.send(sslcore.concat([hdr, ct]))

    # take n bytes from the stream (waiting up to ms in total); nil on timeout
    func need(self, n, ms):
        while len(self.inbuf) < n:
            let part = self.io.recv(16384, ms)
            if part == nil:
                return false
            if len(part) == 0:
                fail("connection closed")
            self.inbuf = sslcore.concat([self.inbuf, part])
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
        let hdr = self.inbuf.slice(0, 5)
        let body = self.inbuf.slice(5, 5 + ln)
        self.inbuf = self.inbuf.slice(5 + ln)
        let type = hdr[0]
        if type == T_CCS:
            if self.v12 and self.rd.pending:
                self.rd.on = true
                self.rd.pending = false
                self.rd.seq = 0
            return [T_CCS, body]
        if not self.rd.on:
            return [type, body]
        if self.v12:
            return self.open12(type, body)
        if type != T_APP:
            fail("unencrypted record after the handshake keys")
        let nonce = xor_seq(self.rd.iv, self.rd.seq)
        self.rd.seq += 1
        let pt = nil
        if self.rd.aead == "gcm":
            pt = sslcore.gcm_open(self.rd.key, nonce, hdr, body)
        else:
            pt = sslcore.chacha_open(self.rd.key, nonce, hdr, body)
        if pt == nil:
            fail("bad record MAC")
        let i = len(pt) - 1
        while i >= 0 and pt[i] == 0:
            i -= 1
        if i < 0:
            fail("empty inner plaintext")
        return [pt[i], pt.slice(0, i)]

    func open12(self, type, body):
        let seq = self.rd.seq
        self.rd.seq += 1
        let pt = nil
        if self.rd.aead == "gcm":
            if len(body) < 24:
                fail("short record")
            let ct = body.slice(8)
            let aad = sslcore.concat([seq8(seq), [type, 3, 3], u16(len(ct) - 16)])
            pt = sslcore.gcm_open(self.rd.key, sslcore.concat([self.rd.iv, body.slice(0, 8)]), aad, ct)
        else:
            if len(body) < 16:
                fail("short record")
            let aad = sslcore.concat([seq8(seq), [type, 3, 3], u16(len(body) - 16)])
            pt = sslcore.chacha_open(self.rd.key, xor_seq(self.rd.iv, seq), aad, body)
        if pt == nil:
            fail("bad record MAC")
        return [type, pt]

    # ---- handshake message reading ----
    # the next whole handshake message [type, body, raw]
    func read_hs(self, ms):
        while true:
            if len(self.hsbuf) >= 4:
                let n = rd24(self.hsbuf, 1)
                if len(self.hsbuf) >= 4 + n:
                    let raw = self.hsbuf.slice(0, 4 + n)
                    self.hsbuf = self.hsbuf.slice(4 + n)
                    return [raw[0], raw.slice(4), raw]
            let r = self.read_record(ms)
            if r == nil:
                fail("handshake timed out")
            if r[0] == T_CCS:
                continue
            if r[0] == T_ALERT:
                self.on_alert(r[1])
                fail("alert during the handshake")
            if r[0] != T_HS:
                fail("unexpected record type " .. to_string(r[0]) .. " during the handshake")
            self.hsbuf = sslcore.concat([self.hsbuf, r[1]])

    func on_alert(self, b):
        if len(b) >= 2 and b[1] == 0:
            self.eof = true
            return nil
        let d = b[1] if len(b) >= 2 else 0
        self.eof = true
        fail("alert " .. to_string(d) .. " from the peer")

    func th(self):
        return sslcore.hash(self.suite.hash, sslcore.concat(self.transcript))

    # ---- keys ----
    func set_dir(self, dir, secret):
        let h = self.suite.hash
        dir.key = expand_label(h, secret, "key", [], self.suite.klen)
        dir.iv = expand_label(h, secret, "iv", [], 12)
        dir.seq = 0
        dir.aead = self.suite.aead
        dir.on = true

    func fin_data(self, secret, thash):
        let h = self.suite.hash
        let fk = expand_label(h, secret, "finished", [], len(thash))
        return sslcore.hmac(h, fk, thash)

    # ---- the client ----
    # a fresh key share for a group: [private, public]
    func make_share(self, group):
        if group == 29:
            let priv = sslcore.random(32)
            return [priv, sslcore.x25519_base(priv)]
        let curve = 256 if group == 23 else 384
        let priv = sslcore.random(curve // 8)
        let pub = sslcore.ec_pub(curve, priv)
        if pub == nil:
            fail("could not make a key share")
        return [priv, pub]

    func client_hello(self, rnd, sid, group, pub, cookie, prefix = []):
        let exts = []
        if self.server_name != nil:
            exts.append(ext(0, vec16(sslcore.concat([[0], vec16(sslcore.from_str(self.server_name))]))))
        exts.append(ext(10, vec16(sslcore.concat([u16(29), u16(23), u16(24)]))))
        exts.append(ext(13, vec16(sslcore.concat([u16(0x0804), u16(0x0805), u16(0x0403), u16(0x0503), u16(0x0807), u16(0x0401), u16(0x0501)]))))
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
        exts.append(ext(43, vec8(vers)))
        exts.append(ext(51, vec16(sslcore.concat([u16(group), vec16(pub)]))))
        if has12:
            exts.append(ext(11, vec8([0])))               # ec_point_formats: uncompressed
            exts.append(ext(23, []))                      # extended_master_secret
            exts.append(ext(0xff01, vec8([])))            # renegotiation_info (initial handshake)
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
        let hl = 0
        exts.append(ext(45, vec8([1])))                                      # psk_key_exchange_modes: psk_dhe_ke (always: servers only issue tickets when asked)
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
        if self.role == "client":
            self.handshake_client()
        else:
            self.handshake_server()

    func handshake_client(self):
        let ss = self.session
        if ss != nil:
            # a ticket is only good for the same server name, and only while its lifetime lasts (a week at most)
            let stale = false
            if self.now != nil and ss.received != nil and (self.now - ss.received > ss.lifetime or self.now - ss.received > 604800):
                stale = true
            if ss.server_name != self.server_name or stale:
                self.session = nil
        let rnd = sslcore.random(32)
        let sid = sslcore.random(32)
        let group = 29
        let share = self.make_share(group)
        let ch = self.client_hello(rnd, sid, group, share[1], nil)
        self.send_record(T_HS, ch)
        # the ServerHello is read before the hash is known: keep the raw messages until the suite is chosen
        let sh = self.read_hs(10000)
        if sh[0] != H_SERVER_HELLO:
            fail("expected a ServerHello")
        let retried = false
        let transcript = nil
        if len(sh[1]) >= 34 and sslcore.hex(sh[1].slice(2, 34)) == HRR_RANDOM:
            # HelloRetryRequest (RFC 8446 4.1.4): the server wants another group; start over with the same random and session id
            let hrr = self.parse_server_hello(sh[1])
            if hrr.group == nil or hrr.group == group or not (hrr.group == 23 or hrr.group == 24):
                fail("the HelloRetryRequest asks for a group we cannot use")
            if hrr.version != 0x0304:
                fail("the server does not speak TLS 1.3")
            self.suite = hrr.suite
            group = hrr.group
            share = self.make_share(group)
            let h0 = self.suite.hash
            let hl0 = 32 if h0 == 256 else 48
            let pre = [sslcore.concat([[254, 0, 0, hl0], sslcore.hash(h0, ch)]), sh[2]]
            let ch2 = self.client_hello(rnd, sid, group, share[1], hrr.cookie, pre)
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
        if sv.version != 0x0304 and sv.legacy == 0x0303 and sv.suite.v12 == true:
            if retried:
                fail("the server changed the protocol version after the HelloRetryRequest")
            self.handshake_client12(ch, rnd, sh, sv, group, share)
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
        transcript.append(sh[2])
        self.transcript = transcript
        let shared = nil
        if group == 29:
            if len(sv.share) != 32:
                fail("bad key share")
            shared = sslcore.x25519(share[0], sv.share)
        else:
            shared = sslcore.ecdh(256 if group == 23 else 384, sv.share, share[0])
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
            if msg[0] != H_CERT:
                fail("expected Certificate")
            self.peer_chain = self.parse_certs(msg[1])
            self.transcript.append(msg[2])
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
        self.transcript.append(msg[2])
        let th_sf = self.th()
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
        let r = {suite: SUITES[cs], version: 0, legacy: rd16(b, 0), psk: nil, group: nil, share: nil, cookie: nil, ems: false, alpn: nil, reneg_ok: true}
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
            elif t == 0xff01:
                r.reneg_ok = (l == 1 and v[0] == 0)
            elif t == 16 and l >= 4:
                r.alpn = sslcore.to_str(v.slice(3, 3 + v[2]))
            o += 4 + l
        return r

    # ---- TLS 1.2 client (ECDHE + AEAD suites, extended master secret required) ----
    func handshake_client12(self, ch, rnd, sh, sv, group, share):
        self.v12 = true
        self.suite = sv.suite
        let srnd = sh[1].slice(2, 34)
        if sslcore.hex(srnd.slice(24, 32)) == DOWNGRADE_12:
            fail("TLS downgrade detected")
        if not sv.ems and self.require_ems:
            fail("the server does not support extended master secret")
        if not sv.reneg_ok:
            fail("bad renegotiation_info")
        self.negotiated_alpn = sv.alpn
        let h = self.suite.hash
        self.transcript = [ch, sh[2]]
        let msg = self.read_hs(10000)
        if msg[0] != H_CERT:
            fail("expected Certificate")
        self.peer_chain = self.parse_certs(msg[1], true)
        self.transcript.append(msg[2])
        let leaf = self.peer_chain[0]
        if (self.suite.kx == "rsa") != (leaf.key_alg == "1.2.840.113549.1.1.1" or leaf.key_alg == "1.2.840.113549.1.1.10"):
            fail("the certificate key does not fit the cipher suite")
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
        let scheme = rd16(ske, 4 + plen)
        let siglen = rd16(ske, 6 + plen)
        if 8 + plen + siglen != len(ske):
            fail("bad ServerKeyExchange")
        let sig = ske.slice(8 + plen)
        self.check_ske_sig(leaf, scheme, sslcore.concat([rnd, srnd, ske.slice(0, 4 + plen)]), sig)
        if sgroup != 29 and sgroup != 23 and sgroup != 24:
            fail("the server chose a group that was not offered")
        msg = self.read_hs(10000)
        let cert_req = false
        let req_algs = nil
        if msg[0] == H_CERT_REQ:
            cert_req = true
            let rq = msg[1]
            if len(rq) >= 1 and 1 + rq[0] + 2 <= len(rq):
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
            pre = sslcore.ecdh(256 if sgroup == 23 else 384, spoint, mine[0])
        if pre == nil:
            fail("bad key share")
        let cke = hs_msg(H_CLIENT_KEY_EXCHANGE, vec8(mine[1]))
        self.send_record(T_HS, cke)
        self.transcript.append(cke)
        let sess_hash = self.th()                      # RFC 7627: up to and including the ClientKeyExchange (not the CertificateVerify)
        if signing:
            let sg = self.client_sign(sslcore.concat(self.transcript), req_algs)
            if sg == nil:
                fail("no signature scheme for the client certificate is acceptable to the server")
            let cvm = hs_msg(H_CERT_VERIFY, sslcore.concat([u16(sg[0]), vec16(sg[1])]))
            self.send_record(T_HS, cvm)
            self.transcript.append(cvm)
        let master = nil
        if sv.ems:
            master = prf(h, pre, "extended master secret", sess_hash, 48)
        else:
            # servers without RFC 7627 (BearSSL 0.6, old embedded stacks): the classic master secret. The attacks it allows need session
            # resumption or renegotiation, and this client does neither in TLS 1.2; set require_ems = true to refuse such servers anyway.
            master = prf(h, pre, "master secret", sslcore.concat([rnd, srnd]), 48)
        let kl = self.suite.klen
        let il = 4 if self.suite.aead == "gcm" else 12
        let kb = prf(h, master, "key expansion", sslcore.concat([srnd, rnd]), 2 * kl + 2 * il)
        self.send_plain(T_CCS, [1])
        self.wr.key = kb.slice(0, kl)
        self.wr.iv = kb.slice(2 * kl, 2 * kl + il)
        self.wr.aead = self.suite.aead
        self.wr.seq = 0
        self.wr.on = true
        self.rd.key = kb.slice(kl, 2 * kl)
        self.rd.iv = kb.slice(2 * kl + il, 2 * kl + 2 * il)
        self.rd.aead = self.suite.aead
        self.rd.seq = 0
        self.rd.pending = true
        let fin = hs_msg(H_FINISHED, prf(h, master, "client finished", self.th(), 12))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        let expect = prf(h, master, "server finished", self.th(), 12)
        while true:
            msg = self.read_hs(10000)
            if msg[0] == H_NEW_TICKET:
                self.transcript.append(msg[2])
                continue
            if msg[0] != H_FINISHED:
                fail("expected the server's Finished")
            if not self.rd.on:
                fail("Finished before ChangeCipherSpec")
            if not sslcore.eq(msg[1], expect):
                fail("bad Finished from the server")
            break
        self.hsbuf = sslcore.concat([[]])

    func check_ske_sig(self, leaf, scheme, data, sig):
        # TLS 1.2 (RFC 5246 7.4.1.4.1): the high byte names the hash, the low byte the algorithm; an ECDSA hash is independent of the key's curve
        let ok = false
        let hid = scheme >> 8
        let alg = scheme & 255
        let hash = 256 if hid == 4 else (384 if hid == 5 else (512 if hid == 6 else 0))
        if scheme == 0x0807:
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
            fail("bad ServerKeyExchange signature")

    func parse_enc_ext(self, b):
        let o = 2
        while o + 4 <= len(b):
            let t = rd16(b, o)
            let l = rd16(b, o + 2)
            if t == 16 and l >= 4:
                let v = b.slice(o + 4, o + 4 + l)
                self.negotiated_alpn = sslcore.to_str(v.slice(3, 3 + v[2]))
            o += 4 + l

    func parse_certs(self, b, v12 = false):
        let ctxl = 0 if v12 else b[0]
        let o = 0 if v12 else 1 + ctxl
        let total = rd24(b, o)
        o += 3
        let end = o + total
        let chain = []
        while o < end:
            let cl = rd24(b, o)
            let der = b.slice(o + 3, o + 3 + cl)
            o += 3 + cl
            if not v12:
                let el = rd16(b, o)
                o += 2 + el
            try:
                chain.append(x509.parse(der))
            catch e:
                fail("unreadable certificate: " .. to_string(e))
        if len(chain) == 0:
            fail("the server sent no certificate")
        if self.verify:
            if self.roots == nil:
                fail("no trusted roots were given (set roots, or verify = false)")
            let why = x509.verify_chain(chain, self.roots, self.server_name, self.now)
            if why != nil:
                fail("certificate rejected: " .. why)
        return chain

    func check_cert_verify(self, b, thash):
        let scheme = rd16(b, 0)
        let sl = rd16(b, 2)
        let sig = b.slice(4, 4 + sl)
        let ctx = sslcore.concat([sslcore.from_str("                                                                "), sslcore.from_str("TLS 1.3, server CertificateVerify"), [0], thash])
        let leaf = self.peer_chain[0]
        let ok = false
        if scheme == 0x0804:
            ok = x509.verify_with(leaf, "rsa-pss", 256, ctx, sig)
        elif scheme == 0x0805:
            ok = x509.verify_with(leaf, "rsa-pss", 384, ctx, sig)
        elif scheme == 0x0403:
            ok = leaf.key_curve == "1.2.840.10045.3.1.7" and x509.verify_with(leaf, "ecdsa", 256, ctx, sig)
        elif scheme == 0x0503:
            ok = leaf.key_curve == "1.3.132.0.34" and x509.verify_with(leaf, "ecdsa", 384, ctx, sig)
        elif scheme == 0x0807:
            ok = x509.verify_with(leaf, "ed25519", 0, ctx, sig)
        else:
            fail("unsupported signature scheme " .. to_string(scheme))
        if not ok:
            fail("bad CertificateVerify signature")

    # ---- the server ----
    func handshake_server(self):
        let msg = self.read_hs(15000)
        if msg[0] != H_CLIENT_HELLO:
            fail("expected a ClientHello")
        let b = msg[1]
        let o = 34
        let sid = b.slice(o + 1, o + 1 + b[o])
        o += 1 + b[o]
        let csl = rd16(b, o)
        let offered = []
        for i in range(csl // 2):
            offered.append(rd16(b, o + 2 + 2 * i))
        o += 2 + csl
        o += 1 + b[o]
        let el = rd16(b, o)
        o += 2
        let end = o + el
        let share = nil
        let tls13 = false
        let sigalgs = []
        while o < end:
            let t = rd16(b, o)
            let l = rd16(b, o + 2)
            let v = b.slice(o + 4, o + 4 + l)
            if t == 43:
                for i in range(1, len(v), 2):
                    if rd16(v, i) == 0x0304:
                        tls13 = true
            elif t == 51:
                let p = 2
                while p + 4 <= len(v):
                    let g = rd16(v, p)
                    let kl = rd16(v, p + 2)
                    if g == 29 and kl == 32:
                        share = v.slice(p + 4, p + 4 + kl)
                    p += 4 + kl
            elif t == 13:
                for i in range(2, len(v), 2):
                    sigalgs.append(rd16(v, i))
            o += 4 + l
        if not tls13 or share == nil:
            fail("the client offers no TLS 1.3 with X25519")
        if self.server_key == nil and self.ed_seed != nil:
            self.server_key = {kind: "ed25519", seed: self.ed_seed}
        if self.server_key == nil:
            fail("no server key")
        let probe = self.sign_with(self.server_key, [], sigalgs)
        if probe == nil:
            fail("the client accepts no signature scheme that matches the server key")
        let cs = 0
        for s in [4865, 4867, 4866]:
            if offered.contains(s):
                cs = s
                break
        if cs == 0:
            fail("no common cipher suite")
        self.suite = SUITES[cs]
        let priv = sslcore.random(32)
        let pub = sslcore.x25519_base(priv)
        let shared = sslcore.x25519(priv, share)
        if shared == nil:
            fail("bad key share")
        let sh_body = sslcore.concat([[3, 3], sslcore.random(32), vec8(sid), u16(cs), [0], vec16(sslcore.concat([ext(43, u16(0x0304)), ext(51, sslcore.concat([u16(29), vec16(pub)]))]))])
        let sh = hs_msg(H_SERVER_HELLO, sh_body)
        self.transcript = [msg[2], sh]
        self.send_record(T_HS, sh)
        self.send_plain(T_CCS, [1])
        let h = self.suite.hash
        let hl = 32 if h == 256 else 48
        let zeros = []
        for i in range(hl):
            zeros.append(0)
        let early = sslcore.hkdf_extract(h, [], zeros)
        let empty_hash = sslcore.hash(h, [])
        let hs = sslcore.hkdf_extract(h, expand_label(h, early, "derived", empty_hash, hl), shared)
        let t1 = self.th()
        let c_hs = expand_label(h, hs, "c hs traffic", t1, hl)
        let s_hs = expand_label(h, hs, "s hs traffic", t1, hl)
        self.set_dir(self.wr, s_hs)
        let ee = hs_msg(H_ENC_EXT, vec16([]))
        self.send_record(T_HS, ee)
        self.transcript.append(ee)
        let entries = []
        for der in self.chain:
            entries.append(sslcore.concat([vec24(der), vec16([])]))
        let cert = hs_msg(H_CERT, sslcore.concat([vec8([]), vec24(sslcore.concat(entries))]))
        self.send_record(T_HS, cert)
        self.transcript.append(cert)
        let ctx = sslcore.concat([sslcore.from_str("                                                                "), sslcore.from_str("TLS 1.3, server CertificateVerify"), [0], self.th()])
        let sg = self.sign_with(self.server_key, ctx, sigalgs)
        let cv = hs_msg(H_CERT_VERIFY, sslcore.concat([u16(sg[0]), vec16(sg[1])]))
        self.send_record(T_HS, cv)
        self.transcript.append(cv)
        let fin = hs_msg(H_FINISHED, self.fin_data(s_hs, self.th()))
        self.send_record(T_HS, fin)
        self.transcript.append(fin)
        let th_sf = self.th()
        let derived2 = expand_label(h, hs, "derived", empty_hash, hl)
        let master = sslcore.hkdf_extract(h, derived2, zeros)
        # read the client's Finished with the handshake keys
        self.set_dir(self.rd, c_hs)
        let m2 = self.read_hs(15000)
        if m2[0] != H_FINISHED:
            fail("expected the client's Finished")
        if not sslcore.eq(m2[1], self.fin_data(c_hs, th_sf)):
            fail("bad Finished from the client")
        self.secret_w = expand_label(h, master, "s ap traffic", th_sf, hl)
        self.secret_r = expand_label(h, master, "c ap traffic", th_sf, hl)
        self.set_dir(self.wr, self.secret_w)
        self.set_dir(self.rd, self.secret_r)
        self.hsbuf = sslcore.concat([[]])

    # ---- application data ----
    func write(self, data):
        let o = 0
        while o < len(data):
            let n = len(data) - o
            if n > 16384:
                n = 16384
            self.send_record(T_APP, data.slice(o, o + n))
            o += n
        return len(data)

    # up to max bytes; empty when the peer closed; nil when nothing came within ms
    func read(self, max, ms):
        while len(self.app) == 0:
            if self.eof:
                return sslcore.concat([[]])
            let r = self.read_record(ms)
            if r == nil:
                return nil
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
                if b[o + 4] == 1:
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
        if k.kind == "ed25519":
            if algs != nil and not algs.contains(0x0807):
                return nil
            return [0x0807, sslcore.ed25519_sign(k.seed, data)]
        let scheme = 0x0403 if k.curve == 256 else 0x0503
        if algs != nil and not algs.contains(scheme):
            return nil
        let rs = sslcore.ecdsa_sign(k.curve, k.priv, sslcore.hash(k.curve, data))
        if rs == nil:
            return nil
        return [scheme, ecdsa_der(rs)]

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
        self.tickets.append({ticket: b.slice(11 + nl, 11 + nl + tl), psk: expand_label(h, self.res_master, "resumption", nonce, hl), age_add: age_add,
                             lifetime: lifetime, hash: h, received: self.now, server_name: self.server_name, alpn: self.negotiated_alpn})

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
