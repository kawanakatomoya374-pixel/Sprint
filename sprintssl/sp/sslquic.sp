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
# read_varint that refuses to run off the end of a frame
func rvi(b, o):
    let r = read_varint(b, o)
    if r == nil:
        fail("truncated frame")
    return r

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

# =====================================================================================================================================================================
# The connection (RFC 9000 / 9001 / 9002), event driven: feed datagrams with receive(), collect datagrams to send with poll(), sleep until next_timeout().
#
#   let c = sslquic.Connection("client", ["h3"], clock)  # clock() -> milliseconds (float ok); server: set c.chain / c.server_key (like ssltls.Conn) before the first receive
#   c.tls.server_name = "example.com"; c.tls.roots = roots   (client)
#   c.connect()                                               # client: start the handshake
#   for dg in c.poll(now): net.send(dg)                       # after every receive() and whenever next_timeout() passes
#   c.established                                             # the handshake finished
#   let id = c.stream_open(true); c.stream_write(id, data, true); c.stream_read(id); c.stream_done(id)
# =====================================================================================================================================================================
import ssltls
import coroutine

const MAX_DG = 1200
const MSS = 1200
const E_NO_ERROR = 0
const E_INTERNAL = 1
const E_FLOW = 3
const E_STREAM_LIMIT = 4
const E_STREAM_STATE = 5
const E_FINAL_SIZE = 6
const E_FRAME = 7
const E_TRANSPORT_PARAM = 8
const E_PROTOCOL_VIOLATION = 10
const E_CRYPTO = 256

const RETRY_KEY = "be0c690b9f66575a1d766b54e368c84e"
const RETRY_NONCE = "461599d35d632bf2239825bb"

# RFC 9001 5.8: the Retry integrity tag over the pseudo packet (original destination connection id + the Retry packet without its tag)
func retry_tag(odcid, body):
    return sslcore.gcm_seal(sslcore.unhex(RETRY_KEY), sslcore.unhex(RETRY_NONCE), sslcore.concat([[len(odcid)], odcid, body]), [])

func zeros16():
    let z = []
    for i in range(16):
        z.append(0)
    return z

func fail(msg):
    throw error("EQUIC", msg)

func vi(v):
    return varint(v)

func mn(a, b):
    return a if a < b else b

func mx(a, b):
    return a if a > b else b

func cat(parts):
    return sslcore.concat(parts)

# ---- reassembly of an offset-addressed byte stream ----
class Reasm:
    let off = 0                  # bytes delivered so far
    let frags = nil              # out-of-order pieces [offset, bytes], sorted
    let held = 0
    func init(self):
        self.frags = []

    # returns the newly contiguous bytes (typed) or nil
    func push(self, o, data):
        let end = o + len(data)
        if end <= self.off or len(data) == 0:
            return nil
        if o < self.off:
            data = data.slice(self.off - o)
            o = self.off
        if o > self.off:
            let i = 0
            while i < len(self.frags) and self.frags[i][0] < o:
                i += 1
            self.frags.insert(i, [o, data])
            self.held += len(data)
            if self.held > 16777216:
                fail("too much out-of-order data")
            if len(self.frags) > 1024:
                fail("too many out-of-order fragments")      # bounds the work per frame: the list is walked on every insert
            return nil
        let parts = [data]
        self.off += len(data)
        while len(self.frags) > 0 and self.frags[0][0] <= self.off:
            let f = self.frags.remove_at(0)
            self.held -= len(f[1])
            let fe = f[0] + len(f[1])
            if fe > self.off:
                parts.append(f[1].slice(self.off - f[0]))
                self.off = fe
        return cat(parts)

class QStream:
    let id = 0
    let sbuf = nil               # everything written so far
    let pending = nil            # ranges [offset, length] still to (re)send
    let sent_hi = 0              # highest offset ever sent + 1
    let fin_set = false          # the app finished writing
    let fin_pending = false      # the FIN flag needs (re)sending
    let peer_max = 0             # how far the peer lets us send
    let rasm = nil
    let rbuf = nil               # delivered, unread bytes
    let final_size = nil
    let fin_read = false         # the app has seen the end
    let local_max = 0            # how far we let the peer send
    let reset_recv = nil
    let reset_sent = false
    let hi = 0
    let early = false            # data arrived in 0-RTT packets (replayable: see Connection.zero_rtt)
    func hi_seen(self):
        return self.hi
    func note_hi(self, v):
        if v > self.hi:
            self.hi = v
    func init(self, id):
        self.id = id
        self.sbuf = cat([[]])
        self.pending = []
        self.rasm = Reasm()
        self.rbuf = cat([[]])

class Space:
    let level = 0
    let keys_r = nil
    let keys_w = nil
    let hp = "aes"
    let next_pn = 0
    let largest_recv = -1
    let ranges = nil             # received packet numbers: ascending [lo, hi]
    let ack_eliciting_unacked = 0
    let ack_due = nil
    let cbuf = nil               # CRYPTO bytes we sent
    let cpending = nil
    let crecv = nil
    let cready = nil
    let sent = nil               # records of packets in flight or unacked
    let largest_acked = -1
    let loss_time = nil
    let last_eliciting = nil
    let probe = 0
    let ecn_in = nil             # ECT(0), ECT(1), CE counts of the packets received in this space
    let ecn_peer = nil           # the counts the peer last reported to us
    let ecn_sent = 0             # packets sent marked ECT(0)
    func init(self, level):
        self.level = level
        self.ecn_in = [0, 0, 0]
        self.ecn_peer = [0, 0, 0]
        self.ranges = []
        self.cbuf = cat([[]])
        self.cpending = []
        self.crecv = Reasm()
        self.cready = []
        self.sent = []

export class Connection:
    let role = ""
    let tls = nil
    let co = nil                 # the TLS handshake coroutine
    let clock = nil
    let now = 0
    let spaces = nil
    let scid = nil
    let dcid = nil
    let odcid = nil              # the destination connection id the Initial keys come from (after a Retry: the server's new one)
    # Retry (RFC 9000 8.1). Server: set retry = true (and a shared token_key when several Connection objects serve one port; peer_addr = bytes of the client's address to bind
    # the token to it): the first Initial is answered with a Retry packet and nothing else happens until it comes back with a valid token, which also lifts the amplification limit.
    let retry = false
    let token_key = nil
    let peer_addr = nil
    let retry_out = nil
    let orig_odcid = nil         # server: the client's very first destination connection id, taken from the token
    let retried = false          # client: a Retry was accepted
    let retry_scid = nil
    # Connection migration (RFC 9000 9). Addresses are opaque values (strings or numbers): pass the sender with receive(dg, now, addr) and send what poll_to(now) returns
    # ([datagram, address] pairs). A server follows a client whose address changed after validating the new path (PATH_CHALLENGE, 3x amplification limit until then, back to
    # the old path when it fails); a client moves with migrate(addr) once the server has issued spare connection ids.
    let cur_addr = nil
    let rx_addr = nil
    let last_len = 0
    let probing = true
    let local_cids = nil
    let next_local_seq = 1
    let peer_cids = nil
    let dcid_seq = 0
    let path_resp = nil
    let probe_out = nil
    let path_chal = nil
    let migrations = 0
    # preferred_address (RFC 9000 9.6). Server: preferred = {ip4: [a, b, c, d], port4: n, ip6: [16 bytes] or nil, port6: n}; a datagram that arrives on that address is passed to receive() with
    # local = "<any label>", and the reply goes to the "<client address>@<label>" that poll_to names (send it from that socket). Client: connects to the address by itself once
    # the handshake is confirmed; poll_to then names it as "ip:port" (or "[v6]:port"), and datagrams from it go to receive() with that same string as their address.
    let rx_ecn = 0
    # ECN (RFC 9000 13.4, RFC 9002 7.1): set ecn = true to mark outgoing packets ECT(0): poll_to(now) then returns [datagram, address, codepoint] with codepoint 2 for ECT(0) and 0
    # otherwise (set that as the IP ECN field), and receive(dg, now, addr, ecn) takes the IP ECN field of the datagram (0 / 1 ECT(1) / 2 ECT(0) / 3 CE). Counts are reported back
    # in ACK_ECN frames whatever this flag says. Marking stops when the peer's counts do not validate; a CE increase is a congestion signal like loss.
    let ecn = false
    let ecn_state = "testing"
    let ecn_test_lost = 0
    let ecn_flags = nil
    let dg_marked = false
    let nomark = false
    let preferred = nil
    let pref_cid = nil
    let pref_label = nil
    let pref_disabled = false
    let rx_local = nil
    let token = nil
    let got_peer_cid = false
    let streams = nil
    let order = nil              # stream ids in creation order
    let established = false
    let confirmed = false
    let closed = false
    let close_reason = nil
    let close_frame = nil
    let close_sent = false
    let peer = nil               # the peer's transport parameters (dict by id)
    let ctrl = nil               # raw control frames to send in 1-RTT packets
    let bytes_recv = 0
    let bytes_sent = 0
    let validated = false
    let handshake_done_pending = false
    let tls_error = nil
    # flow control
    let peer_max_data = 0
    let data_sent = 0
    let local_max_data = 4194304
    let data_recv = 0
    let next_bidi = 0
    let next_uni = 0
    let peer_max_bidi = 0
    let peer_max_uni = 0
    let local_max_bidi = 100
    let local_max_uni = 100
    let peer_opened_bidi = 0
    let peer_opened_uni = 0
    # recovery
    let srtt = nil
    let rttvar = 0
    let min_rtt = nil
    let latest_rtt = 0
    let max_ack_delay = 25
    let pto_count = 0
    let cwnd = 12000
    let ssthresh = nil
    let in_flight = 0
    let recovery_start = nil
    let last_activity = 0
    let idle_timeout = 30000
    let discarded = nil
    let readable_set = nil
    let key_phase = 0
    let sent_with_phase = nil
    let ticket_ready = false
    let stats = nil
    # 0-RTT (RFC 9001 4.6). Client: set `session` (a ticket from tls.tickets) before connect(); stream data written before the handshake ends goes out in 0-RTT packets; early_accepted()
    # says afterwards whether the server took it (when not, the data is sent again in 1-RTT packets by itself). Server: set zero_rtt = true and share one early_replay dict
    # between connections (the anti-replay store); streams with `early` set carry data that can be replayed: only act on idempotent requests until confirmed.
    let session = nil
    let zero_rtt = false
    let early_replay = nil
    let early_w = nil
    let early_r = nil
    let early_hp = "aes"
    let zrtt_used = false
    let zrtt_done = false
    let in_zrtt = false
    let rx_early = false

    func init(self, role, alpn, clock):
        self.role = role
        self.clock = clock
        self.tls = ssltls.Conn(role, nil)
        self.tls.quic = self
        self.tls.alpn = alpn
        self.tls.versions = [0x0304]
        if role == "client":
            self.tls.offer = [4865, 4866, 4867]
            self.tls.pq = true
        self.spaces = [Space(0), Space(1), Space(2)]
        self.streams = {}
        self.order = []
        self.ctrl = []
        self.retry_out = []
        self.ecn_flags = []
        self.path_resp = []
        self.probe_out = []
        self.local_cids = []
        self.peer_cids = []
        self.discarded = [false, false, false]
        self.readable_set = []
        self.scid = sslcore.random(8)
        self.next_bidi = 0 if role == "client" else 1
        self.next_uni = 2 if role == "client" else 3
        self.stats = {sent: 0, lost: 0, retrans: 0, received: 0, ce: 0}
        self.now = clock()
        self.last_activity = self.now

    # ---- local transport parameters ----
    func tp_bytes(self):
        let ps = []
        func add(id, v):
            let b = vi(v)
            ps.append(cat([vi(id), vi(len(b)), b]))
        func addb(id, b):
            ps.append(cat([vi(id), vi(len(b)), b]))
        if self.role == "server":
            addb(0, self.orig_odcid ?? self.odcid)
            if self.orig_odcid != nil:
                addb(0x10, self.scid)
        if self.role == "server" and self.preferred != nil:
            let pa = self.preferred
            if self.pref_cid == nil:
                self.pref_cid = {cid: sslcore.random(8), token: sslcore.random(16)}
            ps.append(cat([vi(0x0d), vi(4 + 2 + 16 + 2 + 1 + 8 + 16), pa.ip4 ?? [0, 0, 0, 0], [((pa.port4 ?? 0) >> 8) & 255, (pa.port4 ?? 0) & 255], pa.ip6 ?? zeros16(), [((pa.port6 ?? 0) >> 8) & 255, (pa.port6 ?? 0) & 255], [8], self.pref_cid.cid, self.pref_cid.token]))
        add(1, self.idle_timeout)
        add(4, self.local_max_data)
        add(5, 1048576)
        add(6, 1048576)
        add(7, 1048576)
        add(8, self.local_max_bidi)
        add(9, self.local_max_uni)
        add(0x0e, 4)
        addb(0x0f, self.scid)
        return cat(ps)

    func parse_tp(self, b):
        let o = 0
        let out = {}
        while o < len(b):
            let id = read_varint(b, o)
            if id == nil:
                fail("bad transport parameters")
            o += id[1]
            let l = read_varint(b, o)
            if l == nil or o + l[1] + l[0] > len(b):
                fail("bad transport parameters")
            o += l[1]
            let body = b.slice(o, o + l[0])
            o += l[0]
            if id[0] == 0 or id[0] == 0x0f or id[0] == 0x10 or id[0] == 0x0d or id[0] == 0x10 or id[0] == 0x02:
                out[id[0]] = body
            else:
                let v = read_varint(body, 0)
                out[id[0]] = v[0] if v != nil else 0
        return out

    # ---- keys and CRYPTO (called from ssltls) ----
    func on_keys(self, is_read, level, secret, suite):
        let sp = self.spaces[level]
        let k = keys_from_secret(suite.hash, secret, suite.klen)
        sp.hp = "chacha" if suite.aead == "chacha" else "aes"
        if is_read:
            sp.keys_r = k
        else:
            sp.keys_w = k

    # keys of the 0-RTT packets: the client writes with them, the server reads
    func on_early_keys(self, is_read, secret, suite):
        let k = keys_from_secret(suite.hash, secret, suite.klen)
        self.early_hp = "chacha" if suite.aead == "chacha" else "aes"
        if is_read:
            self.early_r = k
        else:
            self.early_w = k

    func early_accepted(self):
        return self.tls.early_accepted

    # the limits the server announced on the connection a ticket came from: usable for 0-RTT until the real ones arrive
    func apply_remembered(self, p):
        self.peer = p
        self.peer_max_data = p[4] ?? 0
        self.peer_max_bidi = p[8] ?? 0
        self.peer_max_uni = p[9] ?? 0
        for id in self.order:
            self.init_stream_limits(self.streams[id])

    # the server did not take the early data: every 0-RTT packet counts as lost (without slowing down) and its frames go out again in 1-RTT packets
    func reject_zrtt(self):
        self.zrtt_done = true
        let sp = self.spaces[2]
        let keep = []
        for r in sp.sent:
            if r.zrtt == true and not r.acked and not r.lost:
                r.lost = true
                if r.inflight:
                    self.in_flight -= r.size
                self.requeue(r)
            else:
                keep.append(r)
        sp.sent = keep

    func crypto_out(self, level, data):
        let sp = self.spaces[level]
        sp.cpending.append([len(sp.cbuf), len(data)])
        sp.cbuf = cat([sp.cbuf, data])

    func pull(self, level):
        let sp = self.spaces[level]
        if len(sp.cready) == 0:
            return nil
        let d = cat(sp.cready)
        sp.cready = []
        return d

    func start_tls(self):
        self.tls.quic_tp = self.tp_bytes()
        if self.role == "server" and self.zero_rtt:
            self.tls.max_early_data = 0xffffffff
            self.tls.early_replay = self.early_replay
            self.tls.early_ctx = sslcore.hash(256, cat([vi(self.local_max_data), vi(1048576), vi(1048576), vi(1048576), vi(self.local_max_bidi), vi(self.local_max_uni), vi(4)]))
        if self.role == "client" and self.session != nil:
            self.tls.session = self.session
            self.tls.quic_early = true
            if self.session.quic_tp != nil:
                try:
                    self.apply_remembered(self.parse_tp(self.session.quic_tp))
                catch e:
                    self.tls.quic_early = false
        self.co = coroutine.create(() => self.tls_main(), 60000)
        self.run_tls()

    func tls_main(self):
        try:
            self.tls.handshake()
        catch e:
            self.tls_error = to_string(e)
            return nil

    func run_tls(self):
        if self.co == nil or self.established or self.tls_error != nil:
            self.after_tls()
            return nil
        let rr = coroutine.resume(self.co)
        self.after_tls()

    func after_tls(self):
        if self.tls_error != nil and not self.closed:
            self.fail_conn(E_CRYPTO + self.tls.last_alert, "TLS: " .. self.tls_error)
            return nil
        if self.tls.hs_done and not self.established:
            self.established = true
            if self.tls.peer_tp == nil:
                self.fail_conn(E_TRANSPORT_PARAM, "the peer sent no transport parameters")
                return nil
            try:
                self.apply_peer_tp(self.parse_tp(self.tls.peer_tp))
            catch e:
                self.fail_conn(E_TRANSPORT_PARAM, to_string(e))
                return nil
            if self.zrtt_used and not self.zrtt_done and not self.tls.early_accepted:
                self.reject_zrtt()
            self.early_w = nil
            self.early_r = nil
            if self.role == "server":
                self.handshake_done_pending = true
                self.confirmed = true
                self.discard(1)
            self.local_cids = [{seq: 0, cid: self.scid}]
            self.peer_cids = [{seq: 0, cid: self.dcid, used: true}]
            self.dcid_seq = 0
            let spare = mn(self.peer[0x0e] ?? 2, 4) - 1
            if self.role == "server" and self.pref_cid != nil:
                self.local_cids.append({seq: 1, cid: self.pref_cid.cid})
                self.next_local_seq = 2
                spare -= 1
            for i in range(spare):
                self.issue_cid()
            if self.role == "client" and self.peer[0x0d] != nil and not self.pref_disabled:
                self.note_preferred(self.peer[0x0d])
        # post-handshake CRYPTO (tickets) at the 1-RTT level
        if self.established:
            let d = self.pull(2)
            if d != nil:
                try:
                    self.tls.post_handshake(d)
                catch e:
                    pass

    func apply_peer_tp(self, p):
        self.peer = p
        self.peer_max_data = p[4] ?? 0
        self.peer_max_bidi = p[8] ?? 0
        self.peer_max_uni = p[9] ?? 0
        if p[1] != nil and p[1] > 0:
            self.idle_timeout = mn(self.idle_timeout, p[1])
        if p[0x0b] != nil:
            self.max_ack_delay = p[0x0b]
        if self.role == "client":
            if p[0] == nil or not sslcore.eq(p[0], self.odcid):
                fail("original_destination_connection_id mismatch")
            if p[0x0f] == nil or not sslcore.eq(p[0x0f], self.dcid):
                fail("initial_source_connection_id mismatch")
            if self.retried and (p[0x10] == nil or not sslcore.eq(p[0x10], self.retry_scid)):
                fail("retry_source_connection_id mismatch")
            if not self.retried and p[0x10] != nil:
                fail("retry_source_connection_id without a Retry")
        elif p[0x0f] == nil or not sslcore.eq(p[0x0f], self.dcid):
            fail("initial_source_connection_id mismatch")
        for id in self.order:
            self.init_stream_limits(self.streams[id])

    func init_stream_limits(self, st):
        let p = self.peer ?? {}
        let uni = (st.id & 2) != 0
        let mine = (st.id & 1) == (0 if self.role == "client" else 1)
        if uni:
            st.peer_max = p[7] ?? 0 if mine else 0
        else:
            st.peer_max = (p[6] ?? 0) if mine else (p[5] ?? 0)

    func discard(self, level):
        if self.discarded[level]:
            return nil
        self.discarded[level] = true
        let sp = self.spaces[level]
        for r in sp.sent:
            if r.inflight and not r.acked and not r.lost:
                self.in_flight -= r.size
        sp.sent = []
        sp.keys_r = nil
        sp.keys_w = nil
        sp.loss_time = nil
        sp.ack_due = nil
        sp.cpending = []

    # ---- starting ----
    func connect(self):
        self.odcid = sslcore.random(8)
        self.dcid = self.odcid
        self.install_initial(self.odcid)
        self.start_tls()

    func install_initial(self, odcid):
        let ik = initial_keys(odcid)
        let sp = self.spaces[0]
        sp.hp = "aes"
        if self.role == "client":
            sp.keys_w = ik.client
            sp.keys_r = ik.server
        else:
            sp.keys_w = ik.server
            sp.keys_r = ik.client

    # ---- connection ids and paths (RFC 9000 5.1, 9) ----
    func note_preferred(self, b):
        if len(b) < 4 + 2 + 16 + 2 + 1:
            return nil
        let l = b[24]
        if l < 1 or l > 20 or len(b) != 25 + l + 16:
            fail("bad preferred_address")
        let label = nil
        let any4 = (b[0] | b[1] | b[2] | b[3]) != 0 or ((b[4] << 8) | b[5]) != 0
        if any4:
            label = to_string(b[0]) .. "." .. to_string(b[1]) .. "." .. to_string(b[2]) .. "." .. to_string(b[3]) .. ":" .. to_string((b[4] << 8) | b[5])
        else:
            let g = []
            for i in range(8):
                g.append(sslcore.hex(b.slice(6 + 2 * i, 8 + 2 * i)))
            label = "[" .. g.join(":") .. "]:" .. to_string((b[22] << 8) | b[23])
        self.peer_cids.append({seq: 1, cid: b.slice(25, 25 + l), used: false})
        self.pref_label = label

    func issue_cid(self):
        let seq = self.next_local_seq
        self.next_local_seq += 1
        let cid = sslcore.random(8)
        self.local_cids.append({seq: seq, cid: cid})
        self.ctrl.append(cat([[0x18], vi(seq), vi(0), [8], cid, sslcore.random(16)]))

    func local_cid_known(self, c):
        if len(self.local_cids) == 0:
            return sslcore.eq(c, self.scid)
        for e in self.local_cids:
            if sslcore.eq(e.cid, c):
                return true
        return false

    func unused_peer_cid(self):
        for e in self.peer_cids:
            if not e.used:
                return e
        return nil

    func retire_peer_cid(self, seq):
        self.ctrl.append(cat([[0x19], vi(seq)]))
        let keep = []
        for e in self.peer_cids:
            if e.seq != seq:
                keep.append(e)
        self.peer_cids = keep

    func reset_path_state(self):
        self.srtt = nil
        self.rttvar = 0
        self.min_rtt = nil
        self.cwnd = 12000
        self.ssthresh = nil
        self.recovery_start = nil
        self.pto_count = 0

    # the peer's packets now arrive from a new address (server side, RFC 9000 9.3)
    func start_migration(self, addr):
        let prev = {addr: self.cur_addr, dcid: self.dcid, seq: self.dcid_seq}
        self.cur_addr = addr
        let nc = self.unused_peer_cid()
        if nc != nil:
            self.retire_peer_cid(self.dcid_seq)
            nc.used = true
            self.dcid = nc.cid
            self.dcid_seq = nc.seq
        self.reset_path_state()
        self.validated = false
        self.bytes_recv = self.last_len
        self.bytes_sent = 0
        let data = sslcore.random(8)
        self.path_chal = {data: data, addr: addr, t: self.now, tries: 1, next: self.now + 3 * self.pto_interval(self.spaces[2]), prev: prev, active: false}
        self.ctrl.append(cat([[0x1a], data]))
        self.migrations += 1

    # client: probe `addr` with a fresh connection id; the connection moves once the server answers there
    func migrate(self, addr):
        if self.role != "client" or not self.established or self.closed or self.path_chal != nil or addr == self.cur_addr:
            return false
        let nc = self.unused_peer_cid()
        if nc == nil:
            return false
        self.path_chal = {data: sslcore.random(8), addr: addr, t: self.now, tries: 0, next: self.now, prev: nil, active: true, cid: nc}
        return true

    func on_path_response(self, data):
        let pc = self.path_chal
        if pc == nil or not sslcore.eq(data, pc.data) or self.rx_addr != pc.addr:
            return nil
        self.path_chal = nil
        if pc.active:
            self.retire_peer_cid(self.dcid_seq)
            pc.cid.used = true
            self.dcid = pc.cid.cid
            self.dcid_seq = pc.cid.seq
            self.cur_addr = pc.addr
            self.reset_path_state()
            self.migrations += 1
        else:
            self.validated = true

    # PATH_CHALLENGE / PATH_RESPONSE owed to other addresses, and probes of our own, as [datagram, address]
    func emit_probes(self):
        let sp = self.spaces[2]
        if sp.keys_w == nil or self.closed:
            return nil
        self.nomark = true                                         # probes to other paths are not ECN-tested
        if self.pref_label != nil and self.confirmed and self.path_chal == nil:
            let lab = self.pref_label
            self.pref_label = nil
            self.migrate(lab)
        for pr in self.path_resp:
            if pr[0] == self.cur_addr or pr[0] == nil:
                self.ctrl.append(cat([[0x1b], pr[1]]))
            else:
                self.probe_out.append([self.make_packet(sp, [cat([[0x1b], pr[1]])], [], 0, false), pr[0]])
        self.path_resp = []
        let pc = self.path_chal
        if pc != nil and self.now >= pc.next:
            let iv = mx(self.pto_interval(sp), 100)
            if pc.active:
                if pc.tries >= 4:
                    self.path_chal = nil                               # unreachable: stay on the old path
                else:
                    let keep = self.dcid
                    self.dcid = pc.cid.cid
                    let pkt = self.make_packet(sp, [cat([[0x1a], pc.data])], [], 1200, false)
                    self.dcid = keep
                    self.probe_out.append([pkt, pc.addr])
                    pc.tries += 1
                    pc.next = self.now + iv * (1 << pc.tries)
            else:
                if pc.tries >= 3:
                    # the new path did not validate: back to the old one
                    if pc.prev != nil and pc.prev.addr != nil:
                        self.cur_addr = pc.prev.addr
                    self.validated = true
                    self.path_chal = nil
                else:
                    self.ctrl.append(cat([[0x1a], pc.data]))
                    pc.tries += 1
                    pc.next = self.now + iv * (1 << pc.tries)
        self.nomark = false

    # ---- Retry ----
    func token_mac(self, ts, orig):
        let key = self.token_key ?? self.scid
        return sslcore.hmac(256, key, sslcore.concat([sslcore.from_str("sprint retry"), [len(self.scid)], self.scid, self.peer_addr ?? [], ts, orig]))

    func send_retry(self, odcid, client_scid):
        let t = to_int(self.now // 1000)
        let ts = [(t >> 24) & 255, (t >> 16) & 255, (t >> 8) & 255, t & 255]
        let tok = sslcore.concat([ts, [len(odcid)], odcid, self.token_mac(ts, odcid).slice(0, 16)])
        let body = sslcore.concat([[0xf0 | (sslcore.random(1)[0] & 15), 0, 0, 0, 1, len(client_scid)], client_scid, [len(self.scid)], self.scid, tok])
        self.retry_out.append(sslcore.concat([body, retry_tag(odcid, body)]))

    # the original destination connection id the token vouches for, or nil
    func check_token(self, tok, dcid):
        if len(tok) < 5 or len(tok) != 5 + tok[4] + 16 or not sslcore.eq(dcid, self.scid):
            return nil
        let ts = tok.slice(0, 4)
        let orig = tok.slice(5, 5 + tok[4])
        if not sslcore.eq(tok.slice(5 + tok[4]), self.token_mac(ts, orig).slice(0, 16)):
            return nil
        let t = (ts[0] << 24) | (ts[1] << 16) | (ts[2] << 8) | ts[3]
        let age = self.now // 1000 - t
        if age < -5 or age > 30:
            return nil
        return orig

    func on_retry(self, scid, tok):
        self.retried = true
        self.retry_scid = scid
        self.token = tok
        self.dcid = scid
        self.install_initial(scid)
        # everything sent so far (Initial, and 0-RTT that used the old connection id) goes out again, without a congestion reaction
        for lvl in [0, 2]:
            let sp = self.spaces[lvl]
            let keep = []
            for r in sp.sent:
                if lvl == 0 or r.zrtt:
                    if r.inflight and not r.lost and not r.acked:
                        self.in_flight -= r.size
                    r.lost = true
                    self.requeue(r)
                else:
                    keep.append(r)
            sp.sent = keep
            sp.last_eliciting = nil
            sp.loss_time = nil
            sp.probe = 0

    # ---- errors ----
    func fail_conn(self, code, why):
        if self.closed:
            return nil
        self.closed = true
        self.close_reason = why
        self.close_frame = cat([[0x1c], vi(code), vi(0), vi(len(why)), sslcore.from_str(why)])

    func app_close(self, code, why = ""):
        if self.closed:
            return nil
        self.closed = true
        self.close_reason = why
        self.close_frame = cat([[0x1d], vi(code), vi(len(why)), sslcore.from_str(why)])

    # ---- receiving ----
    func receive(self, dg, now, addr = nil, ecn = 0, local = nil):
        self.now = now
        self.rx_addr = addr if local == nil or addr == nil else addr .. "@" .. local
        self.rx_ecn = ecn
        self.last_len = len(dg)
        if self.cur_addr == nil:
            self.cur_addr = addr
        self.last_activity = now
        self.stats.received += 1
        self.bytes_recv += len(dg)
        if self.closed:
            return nil
        let o = 0
        let first = true
        while o < len(dg):
            let n = nil
            try:
                n = self.recv_packet(dg, o, first)
            catch e:
                self.fail_conn(E_PROTOCOL_VIOLATION, to_string(e))
                return nil
            if n == nil or n <= 0:
                break
            first = false
            o += n
            if self.closed:
                break

    # returns the bytes this packet occupies, or nil to drop the rest of the datagram
    func recv_packet(self, dg, o, first):
        let b0 = dg[o]
        let long = (b0 & 128) != 0
        if long:
            if o + 7 > len(dg):
                return nil
            let ver = (dg[o + 1] << 24) | (dg[o + 2] << 16) | (dg[o + 3] << 8) | dg[o + 4]
            let dl = dg[o + 5]
            if dl > 20 or o + 6 + dl + 1 > len(dg):
                return nil
            let dcid = dg.slice(o + 6, o + 6 + dl)
            let sl = dg[o + 6 + dl]
            let p = o + 7 + dl
            if sl > 20 or p + sl > len(dg):
                return nil
            let scid = dg.slice(p, p + sl)
            p += sl
            if ver != 1:
                return nil
            let type = (b0 >> 4) & 3
            if type == 3:
                if self.role != "client" or self.got_peer_cid or self.retried or not sslcore.eq(dcid, self.scid) or len(dg) - p < 17:
                    return nil
                if not sslcore.eq(dg.slice(len(dg) - 16), retry_tag(self.odcid, dg.slice(o, len(dg) - 16))):
                    return nil                                         # not authentic: ignore
                self.on_retry(scid, dg.slice(p, len(dg) - 16))
                return len(dg) - o
            if type == 1 and self.role != "server":
                return nil
            let tok = nil
            if type == 0:
                let tl = read_varint(dg, p)
                if tl == nil or p + tl[1] + tl[0] > len(dg):
                    return nil
                tok = dg.slice(p + tl[1], p + tl[1] + tl[0])
                p += tl[1] + tl[0]
            let ln = read_varint(dg, p)
            if ln == nil or p + ln[1] + ln[0] > len(dg):
                return nil
            p += ln[1]
            let end = p + ln[0]
            let level = 0 if type == 0 else (2 if type == 1 else 1)
            if self.role == "server" and level == 0 and self.odcid == nil:
                if len(dg) < 1200 or not first:
                    return nil
                if self.retry:
                    if len(tok) == 0:
                        self.send_retry(dcid, scid)
                        return len(dg) - o
                    self.orig_odcid = self.check_token(tok, dcid)
                    if self.orig_odcid == nil:
                        return nil                                     # bad or stale token: drop
                    self.validated = true
                self.odcid = dcid
                self.dcid = scid
                self.got_peer_cid = true
                self.install_initial(dcid)
                self.start_tls()
            if not sslcore.eq(dcid, self.scid) and not (self.role == "server" and (level == 0 or type == 1) and self.odcid != nil and sslcore.eq(dcid, self.odcid)):
                return end - o
            let sp = self.spaces[level]
            if type == 1:
                # 0-RTT: only with early keys (the ClientHello that earned them is processed first, even in the same datagram)
                if self.early_r == nil or self.spaces[2].keys_r != nil:
                    return end - o
                let zr = unprotect(self.early_r, self.early_hp, dg.slice(o, end), p - o, sp.largest_recv)
                if zr == nil:
                    return end - o
                self.rx_early = true
                try:
                    self.process_payload(2, zr.pn, zr.payload)
                catch e:
                    self.rx_early = false
                    throw e
                self.rx_early = false
                self.run_tls()
                return end - o
            if sp.keys_r == nil:
                return end - o
            let pkt = dg.slice(o, end)
            let r = unprotect(sp.keys_r, sp.hp, pkt, p - o, sp.largest_recv)
            if r == nil:
                return end - o
            if self.role == "client" and not self.got_peer_cid:
                self.dcid = scid                                       # the server's chosen connection id
                self.got_peer_cid = true
            if self.role == "server" and level == 1:
                self.validated = true
                self.discard(0)
            self.process_payload(level, r.pn, r.payload)
            self.run_tls()
            return end - o
        # short header
        if o + 1 + 8 + 4 + 16 > len(dg):
            return nil
        if not self.local_cid_known(dg.slice(o + 1, o + 9)):
            return nil
        let sp = self.spaces[2]
        if sp.keys_r == nil:
            return nil
        let pkt = dg.slice(o)
        let r = unprotect(sp.keys_r, sp.hp, pkt, 9, sp.largest_recv)
        let phase = (b0 >> 2) & 1
        if r == nil or ((r.header[0] >> 2) & 1) != self.key_phase:
            let nk = next_keys(sp.keys_r)
            let r2 = unprotect(nk, sp.hp, pkt, 9, sp.largest_recv)
            if r2 != nil and ((r2.header[0] >> 2) & 1) != self.key_phase:
                sp.keys_r = nk                                         # the peer updated its keys
                sp.keys_w = next_keys(sp.keys_w)
                self.key_phase = 1 - self.key_phase
                self.sent_with_phase = nil
                r = r2
            elif r == nil:
                return nil
        let prev_largest = sp.largest_recv
        self.process_payload(2, r.pn, r.payload)
        self.run_tls()
        if self.role == "server" and self.established and not self.closed and self.rx_addr != nil and self.cur_addr != nil and self.rx_addr != self.cur_addr and not self.probing and r.pn > prev_largest:
            self.start_migration(self.rx_addr)
        return len(dg) - o

    func note_received(self, sp, pn, eliciting):
        let rs = sp.ranges
        let placed = false
        let i = 0
        while i < len(rs):
            if pn >= rs[i][0] and pn <= rs[i][1]:
                placed = true
                break
            if pn == rs[i][1] + 1:
                rs[i][1] = pn
                if i + 1 < len(rs) and rs[i + 1][0] == pn + 1:
                    rs[i][1] = rs[i + 1][1]
                    rs.remove_at(i + 1)
                placed = true
                break
            if pn == rs[i][0] - 1:
                rs[i][0] = pn
                placed = true
                break
            if pn < rs[i][0] - 1:
                break
            i += 1
        if not placed:
            rs.insert(i, [pn, pn])
        if len(rs) > 64:
            rs.remove_at(0)
        if pn > sp.largest_recv:
            sp.largest_recv = pn
        if eliciting:
            sp.ack_eliciting_unacked += 1
            let immediate = sp.level < 2 or sp.ack_eliciting_unacked >= 2 or len(rs) > 1
            if immediate:
                sp.ack_due = self.now
            elif sp.ack_due == nil:
                sp.ack_due = self.now + mn(self.max_ack_delay, 10)

    func process_payload(self, level, pn, payload):
        let sp = self.spaces[level]
        # a duplicate packet is processed once
        for r in sp.ranges:
            if pn >= r[0] and pn <= r[1]:
                return nil
        if self.rx_ecn == 2:
            sp.ecn_in[0] += 1
        elif self.rx_ecn == 1:
            sp.ecn_in[1] += 1
        elif self.rx_ecn == 3:
            sp.ecn_in[2] += 1
        let eliciting = false
        let o = 0
        let n = len(payload)
        self.probing = true
        while o < n:
            let t = rvi(payload, o)
            o += t[1]
            let ft = t[0]
            if ft == 0:
                continue
            if ft != 0x18 and ft != 0x1a and ft != 0x1b:
                self.probing = false
            if ft == 1:
                eliciting = true
                continue
            if self.rx_early and (ft == 2 or ft == 3 or ft == 6 or ft == 7 or ft == 0x1e or ft == 0x1b or ft == 0x19):
                fail("a frame that is not allowed in 0-RTT packets")
            if ft == 2 or ft == 3:
                o = self.on_ack(sp, payload, o, ft == 3)
                continue
            eliciting = true
            if ft == 6:
                let off = rvi(payload, o)
                o += off[1]
                let l = rvi(payload, o)
                o += l[1]
                if o + l[0] > n:
                    fail("truncated CRYPTO frame")
                let got = sp.crecv.push(off[0], payload.slice(o, o + l[0]))
                if got != nil:
                    sp.cready.append(got)
                o += l[0]
            elif ft >= 8 and ft <= 15:
                o = self.on_stream(payload, o, ft)
            elif ft == 0x1e:
                self.fail_if_not_app(level)
                self.confirmed = true
                self.discard(1)
            elif ft == 0x1c or ft == 0x1d:
                let code = rvi(payload, o)
                o += code[1]
                if ft == 0x1c:
                    let x = rvi(payload, o)
                    o += x[1]
                let rl = rvi(payload, o)
                o += rl[1]
                if o + rl[0] > n:
                    fail("truncated CONNECTION_CLOSE")
                let why = sslcore.to_str(payload.slice(o, o + rl[0]))
                o += rl[0]
                self.closed = true
                self.close_reason = "peer closed (" .. ("transport " if ft == 0x1c else "application ") .. to_string(code[0]) .. "): " .. why
                self.close_sent = true
                return nil
            elif ft == 0x10:
                let v = rvi(payload, o)
                o += v[1]
                self.peer_max_data = mx(self.peer_max_data, v[0])
            elif ft == 0x11:
                let id = rvi(payload, o)
                o += id[1]
                let v = rvi(payload, o)
                o += v[1]
                let st = self.streams[id[0]]
                if st != nil:
                    st.peer_max = mx(st.peer_max, v[0])
            elif ft == 0x12:
                let v = rvi(payload, o)
                o += v[1]
                self.peer_max_bidi = mx(self.peer_max_bidi, v[0])
            elif ft == 0x13:
                let v = rvi(payload, o)
                o += v[1]
                self.peer_max_uni = mx(self.peer_max_uni, v[0])
            elif ft == 0x14 or ft == 0x16 or ft == 0x17:
                let v = rvi(payload, o)
                o += v[1]
            elif ft == 0x15:
                let id = rvi(payload, o)
                o += id[1]
                let v = rvi(payload, o)
                o += v[1]
            elif ft == 0x18:
                let seq = rvi(payload, o)
                if seq == nil:
                    fail("bad NEW_CONNECTION_ID")
                o += seq[1]
                let rp = rvi(payload, o)
                if rp == nil:
                    fail("bad NEW_CONNECTION_ID")
                o += rp[1]
                if o >= n:
                    fail("bad NEW_CONNECTION_ID")
                let l = payload[o]
                if l < 1 or l > 20 or o + 1 + l + 16 > n or rp[0] > seq[0]:
                    fail("bad NEW_CONNECTION_ID")
                let cid = payload.slice(o + 1, o + 1 + l)
                o += 1 + l + 16
                let have = false
                for e in self.peer_cids:
                    if e.seq == seq[0]:
                        have = true
                if not have and self.established:
                    self.peer_cids.append({seq: seq[0], cid: cid, used: false})
                    if len(self.peer_cids) > 8:
                        fail("too many connection ids")
                    if rp[0] > 0:
                        for e in self.peer_cids:
                            if e.seq < rp[0] and e.seq != self.dcid_seq:
                                self.retire_peer_cid(e.seq)
            elif ft == 0x19:
                let seq = rvi(payload, o)
                if seq == nil:
                    fail("bad RETIRE_CONNECTION_ID")
                o += seq[1]
                if seq[0] >= self.next_local_seq:
                    fail("RETIRE_CONNECTION_ID for a sequence number never issued")
                let keep = []
                let hit = false
                for e in self.local_cids:
                    if e.seq == seq[0]:
                        hit = true
                    else:
                        keep.append(e)
                if hit and len(keep) > 0:
                    self.local_cids = keep
                    self.issue_cid()
            elif ft == 0x1a:
                if o + 8 > n:
                    fail("truncated PATH_CHALLENGE")
                self.path_resp.append([self.rx_addr, payload.slice(o, o + 8)])
                o += 8
            elif ft == 0x1b:
                if o + 8 > n:
                    fail("truncated PATH_RESPONSE")
                self.on_path_response(payload.slice(o, o + 8))
                o += 8
            elif ft == 0x07:
                let l = rvi(payload, o)
                o += l[1] + l[0]
                if o > n:
                    fail("truncated NEW_TOKEN")
            elif ft == 0x04:
                let id = rvi(payload, o)
                o += id[1]
                let ec = rvi(payload, o)
                o += ec[1]
                let fs = rvi(payload, o)
                o += fs[1]
                let st = self.streams[id[0]]
                if st != nil:
                    st.reset_recv = ec[0]
                    st.final_size = fs[0]
                    self.mark_readable(st.id)
            elif ft == 0x05:
                let id = rvi(payload, o)
                o += id[1]
                let ec = rvi(payload, o)
                o += ec[1]
                let st = self.streams[id[0]]
                if st != nil and not st.reset_sent:
                    st.reset_sent = true
                    self.ctrl.append(cat([[0x04], vi(st.id), vi(ec[0]), vi(st.sent_hi)]))
            else:
                fail("unknown frame type " .. to_string(ft))
        self.note_received(sp, pn, eliciting)

    func fail_if_not_app(self, level):
        if level != 2 or self.role != "client":
            fail("HANDSHAKE_DONE in the wrong place")

    func mark_readable(self, id):
        for x in self.readable_set:
            if x == id:
                return nil
        self.readable_set.append(id)

    # ---- STREAM frames ----
    func get_stream(self, id, create):
        let st = self.streams[id]
        if st != nil or not create:
            return st
        let mine = (id & 1) == (0 if self.role == "client" else 1)
        let uni = (id & 2) != 0
        if mine:
            return nil                                                  # a stream we have not opened
        let idx = id >> 2
        if uni:
            if idx >= self.local_max_uni:
                fail("stream limit exceeded")
            self.peer_opened_uni = mx(self.peer_opened_uni, idx + 1)
        else:
            if idx >= self.local_max_bidi:
                fail("stream limit exceeded")
            self.peer_opened_bidi = mx(self.peer_opened_bidi, idx + 1)
        st = QStream(id)
        st.local_max = 1048576
        self.streams[id] = st
        self.order.append(id)
        self.init_stream_limits(st)
        return st

    func on_stream(self, p, o, ft):
        let id = rvi(p, o)
        o += id[1]
        let off = [0, 0]
        if (ft & 4) != 0:
            off = rvi(p, o)
            o += off[1]
        let len_ = 0
        if (ft & 2) != 0:
            let l = rvi(p, o)
            o += l[1]
            len_ = l[0]
        else:
            len_ = len(p) - o
        if o + len_ > len(p):
            fail("truncated STREAM frame")
        let data = p.slice(o, o + len_)
        o += len_
        let st = self.get_stream(id[0], true)
        if st == nil:
            fail("STREAM frame on a stream that was never opened")
        if self.rx_early:
            st.early = true
        let end = off[0] + len_
        if end > st.local_max:
            fail("stream flow control exceeded")
        if st.final_size != nil and (end > st.final_size or ((ft & 1) != 0 and end != st.final_size)):
            fail("final size changed")
        let hi_before = st.rasm.off
        let got = st.rasm.push(off[0], data)
        # connection level accounting counts the highest offset seen
        let grew = mx(0, end - st.hi_seen())
        st.note_hi(end)
        self.data_recv += grew
        if self.data_recv > self.local_max_data:
            fail("connection flow control exceeded")
        if (ft & 1) != 0:
            st.final_size = end
        if got != nil:
            st.rbuf = cat([st.rbuf, got])
        if got != nil or ((ft & 1) != 0):
            self.mark_readable(st.id)
        # open the windows again as the data comes in
        if self.data_recv * 2 > self.local_max_data:
            self.local_max_data += 4194304
            self.ctrl.append(cat([[0x10], vi(self.local_max_data)]))
        if end * 2 > st.local_max and st.final_size == nil:
            st.local_max += 1048576
            self.ctrl.append(cat([[0x11], vi(st.id), vi(st.local_max)]))
        return o

    # ---- ACK frames ----
    func on_ack(self, sp, p, o, ecn):
        let largest = rvi(p, o)
        o += largest[1]
        let delay = rvi(p, o)
        o += delay[1]
        let cnt = rvi(p, o)
        o += cnt[1]
        let first = rvi(p, o)
        o += first[1]
        let ranges = []
        let hi = largest[0]
        let lo = hi - first[0]
        if lo < 0:
            fail("bad ACK range")
        ranges.append([lo, hi])
        for i in range(cnt[0]):
            let gap = rvi(p, o)
            o += gap[1]
            let ln = rvi(p, o)
            o += ln[1]
            hi = lo - gap[0] - 2
            lo = hi - ln[0]
            if lo < 0:
                fail("bad ACK range")
            ranges.append([lo, hi])
        let counts = nil
        if ecn:
            counts = []
            for i in range(3):
                let x = rvi(p, o)
                if x == nil:
                    fail("truncated ACK_ECN")
                o += x[1]
                counts.append(x[0])
        if largest[0] >= sp.next_pn:
            fail("an ACK for a packet that was never sent")
        self.handle_ack(sp, ranges, largest[0], mn(delay[0], 1 << 40) * 8, counts)      # clamped: a 62-bit value times 8 overflows
        return o

    func handle_ack(self, sp, ranges, largest, delay_us, counts = nil):
        let newly = []
        let keep = []
        for r in sp.sent:
            let hit = false
            for rg in ranges:
                if r.pn >= rg[0] and r.pn <= rg[1]:
                    hit = true
                    break
            if hit and not r.acked:
                r.acked = true
                newly.append(r)
            else:
                keep.append(r)
        sp.sent = keep
        if len(newly) == 0:
            return nil
        if largest > sp.largest_acked:
            sp.largest_acked = largest
        if self.ecn and self.ecn_state != "failed":
            self.ecn_validate(sp, newly, counts)
        let eliciting_newly = false
        for r in newly:
            if r.pn == largest and r.eliciting:
                let rtt = self.now - r.t
                let d = delay_us / 1000
                if self.confirmed:
                    d = mn(d, self.max_ack_delay)
                else:
                    d = 0
                self.update_rtt(rtt, d)
            if r.eliciting:
                eliciting_newly = true
            if r.inflight:
                self.in_flight -= r.size
                self.cc_on_ack(r)
        self.pto_count = 0
        self.detect_loss(sp)

    # RFC 9000 13.4.2.1: the peer's counts must account for every newly acknowledged marked packet, never exceed what we sent, never grow ECT(1)
    func ecn_validate(self, sp, newly, counts):
        let nm = 0
        let latest = 0
        for r in newly:
            if r.ecn:
                nm += 1
                if r.t > latest:
                    latest = r.t
        if nm == 0 and counts == nil:
            return nil
        if counts == nil:
            self.ecn_state = "failed"                                  # marked packets were acknowledged without counts
            return nil
        let d0 = counts[0] - sp.ecn_peer[0]
        let d1 = counts[1] - sp.ecn_peer[1]
        let dce = counts[2] - sp.ecn_peer[2]
        if d0 < 0 or d1 != 0 or dce < 0 or d0 + dce < nm or counts[0] + counts[2] > sp.ecn_sent:
            self.ecn_state = "failed"
            return nil
        sp.ecn_peer = counts
        if nm > 0 and self.ecn_state == "testing":
            self.ecn_state = "capable"
        if dce > 0:
            self.stats.ce += 1
            if self.recovery_start == nil or latest > self.recovery_start:
                self.recovery_start = self.now                         # a congestion event without loss (RFC 9002 7.1)
                self.ssthresh = mx(self.cwnd // 2, 2 * MSS)
                self.cwnd = self.ssthresh

    func update_rtt(self, rtt, ack_delay):
        self.latest_rtt = rtt
        if self.min_rtt == nil or rtt < self.min_rtt:
            self.min_rtt = rtt
        let adj = rtt
        if rtt - ack_delay >= self.min_rtt:
            adj = rtt - ack_delay
        if self.srtt == nil:
            self.srtt = adj
            self.rttvar = adj / 2
        else:
            let diff = self.srtt - adj
            if diff < 0:
                diff = 0 - diff
            self.rttvar = 0.75 * self.rttvar + 0.25 * diff
            self.srtt = 0.875 * self.srtt + 0.125 * adj

    func cc_on_ack(self, r):
        if self.recovery_start != nil and r.t <= self.recovery_start:
            return nil
        if self.ssthresh == nil or self.cwnd < self.ssthresh:
            self.cwnd += r.size
        else:
            self.cwnd += (MSS * r.size) // self.cwnd

    func detect_loss(self, sp):
        sp.loss_time = nil
        if sp.largest_acked < 0:
            return nil
        let base = self.latest_rtt if self.srtt == nil else mx(self.srtt, self.latest_rtt)
        let delay = mx(base * 9 / 8, 1)
        let lost_t = self.now - delay
        let keep = []
        let lost = []
        for r in sp.sent:
            if r.pn > sp.largest_acked:
                keep.append(r)
            elif r.pn + 3 <= sp.largest_acked or r.t <= lost_t:
                lost.append(r)
            else:
                keep.append(r)
                let t = r.t + delay
                if sp.loss_time == nil or t < sp.loss_time:
                    sp.loss_time = t
        sp.sent = keep
        for r in lost:
            self.on_lost(r)

    func on_lost(self, r):
        r.lost = true
        self.stats.lost += 1
        if r.ecn and self.ecn_state == "testing":
            self.ecn_test_lost += 1
            if self.ecn_test_lost >= 10:
                self.ecn_state = "failed"                              # nothing marked ever got through
        if r.inflight:
            self.in_flight -= r.size
            if self.recovery_start == nil or r.t > self.recovery_start:
                self.recovery_start = self.now
                self.ssthresh = mx(self.cwnd // 2, 2 * MSS)
                self.cwnd = self.ssthresh
        self.requeue(r)

    func requeue(self, r):
        for f in r.frames:
            let k = f[0]
            if k == "crypto":
                self.spaces[r.level].cpending.append([f[1], f[2]])
            elif k == "stream":
                let st = self.streams[f[1]]
                if st != nil:
                    st.pending.append([f[2], f[3]])
                    if f[4]:
                        st.fin_pending = true
            elif k == "raw":
                self.ctrl.append(f[1])

    # ---- timers ----
    func pto_interval(self, sp):
        let base = 333 * 3 if self.srtt == nil else self.srtt + mx(4 * self.rttvar, 1)
        if sp.level == 2 and self.confirmed:
            base += self.max_ack_delay
        let k = self.pto_count
        let f = 1
        for i in range(mn(k, 10)):
            f = f * 2
        return base * f

    # earliest of: loss timers, PTO; [time, space, kind]
    func timer(self):
        let best = nil
        for sp in self.spaces:
            if sp.loss_time != nil and (best == nil or sp.loss_time < best[0]):
                best = [sp.loss_time, sp, "loss"]
        if best != nil:
            return best
        if self.role == "server" and not self.validated and self.bytes_sent >= 3 * self.bytes_recv:
            return nil
        for sp in self.spaces:
            if sp.keys_w == nil:
                continue
            if sp.level == 2 and not self.confirmed:
                continue
            let last = nil
            for r in sp.sent:
                if r.eliciting and (last == nil or r.t > last):
                    last = r.t
            if last == nil:
                if self.role == "client" and not self.confirmed and sp.last_eliciting != nil and len(self.spaces[1].sent) + len(self.spaces[0].sent) == 0 and sp.level == (1 if self.spaces[1].keys_w != nil else 0):
                    last = sp.last_eliciting
                else:
                    continue
            let t = last + self.pto_interval(sp)
            if best == nil or t < best[0]:
                best = [t, sp, "pto"]
        return best

    func next_timeout(self):
        if self.closed:
            return nil
        let t = self.timer()
        let best = nil
        if t != nil:
            best = t[0]
        for sp in self.spaces:
            if sp.ack_due != nil and (best == nil or sp.ack_due < best):
                best = sp.ack_due
        if self.path_chal != nil and (best == nil or self.path_chal.next < best):
            best = self.path_chal.next
        let idle = self.last_activity + self.idle_timeout
        if best == nil or idle < best:
            best = idle
        return best

    func handle_timers(self, now):
        self.now = now
        if now - self.last_activity >= self.idle_timeout and not self.closed:
            self.closed = true
            self.close_reason = "idle timeout"
            self.close_sent = true
            return nil
        let t = self.timer()
        if t == nil or t[0] > now:
            return nil
        let sp = t[1]
        if t[2] == "loss":
            self.detect_loss(sp)
            return nil
        # PTO: probe with fresh packets, retransmitting the oldest unacked data when there is some
        self.pto_count += 1
        sp.probe = 2
        if len(sp.sent) > 0:
            let r = sp.sent[0]
            self.requeue(r)
            self.stats.retrans += 1

    # ---- sending ----
    func can_send_bytes(self, n):
        if self.role == "server" and not self.validated:
            return self.bytes_sent + n <= 3 * self.bytes_recv
        return true

    # datagrams for the current path only (single-path users); probes for other addresses are dropped
    func poll(self, now):
        let r = self.poll_main(now)
        self.probe_out = []
        self.ecn_flags = []
        return r

    # [[datagram, destination address] ...]
    func poll_to(self, now):
        let r = self.poll_main(now)
        let res = []
        let k = len(self.ecn_flags) - len(r)
        for i in range(len(r)):
            let mk = k >= 0 and self.ecn_flags[k + i]
            res.append([r[i], self.cur_addr, 2 if mk else 0])
        for p in self.probe_out:
            res.append([p[0], p[1], 0])
        self.probe_out = []
        self.ecn_flags = []
        return res

    func poll_main(self, now):
        self.now = now
        self.handle_timers(now)
        self.emit_probes()
        let out = []
        if len(self.retry_out) > 0:
            out = self.retry_out
            self.retry_out = []
        if self.closed:
            if not self.close_sent and self.close_frame != nil:
                self.close_sent = true
                let dg = self.build_close()
                if dg != nil:
                    out.append(dg)
            return out
        for i in range(64):
            self.dg_marked = false
            let dg = self.build_datagram()
            if dg == nil:
                break
            out.append(dg)
            self.ecn_flags.append(self.dg_marked)
        return out

    func build_close(self):
        let level = 2
        while level >= 0 and self.spaces[level].keys_w == nil:
            level -= 1
        if level < 0:
            return nil
        let sp = self.spaces[level]
        let frames = [self.close_frame]
        return self.make_packet(sp, frames, [], 0, false)

    # a packet for `sp` carrying the frame byte strings; pad_to: total packet size wanted (0 for none)
    func make_packet(self, sp, frames, rec_frames, pad_to, eliciting):
        let pn = sp.next_pn
        sp.next_pn += 1
        let payload = cat(frames)
        let header = nil
        let pn_bytes = [(pn >> 24) & 255, (pn >> 16) & 255, (pn >> 8) & 255, pn & 255]
        let long = sp.level < 2 or self.in_zrtt
        let overhead = 0
        if long:
            let type = 1 if self.in_zrtt else (0 if sp.level == 0 else 2)
            let tok = ([0] if self.token == nil or self.role != "client" else cat([vi(len(self.token)), self.token])) if sp.level == 0 else []
            let hlen = 1 + 4 + 1 + len(self.dcid) + 1 + len(self.scid) + len(tok) + 2 + 4
            overhead = hlen + 16
            if pad_to > 0 and len(payload) + overhead < pad_to:
                payload = cat([payload, self.zeros(pad_to - overhead - len(payload))])
            let length = 4 + len(payload) + 16
            header = cat([[0xc0 | (type << 4) | 3, 0, 0, 0, 1, len(self.dcid)], self.dcid, [len(self.scid)], self.scid, tok, [0x40 | (length >> 8), length & 255], pn_bytes])
        else:
            overhead = 1 + len(self.dcid) + 4 + 16
            if pad_to > 0 and len(payload) + overhead < pad_to:
                payload = cat([payload, self.zeros(pad_to - overhead - len(payload))])
            header = cat([[0x40 | (self.key_phase << 2) | 3], self.dcid, pn_bytes])
        let pkt = nil
        if self.in_zrtt:
            pkt = protect(self.early_w, self.early_hp, pn, header, payload)
        else:
            pkt = protect(sp.keys_w, sp.hp, pn, header, payload)
        sp.next_pn = sp.next_pn
        let mark = self.ecn and self.ecn_state != "failed" and not self.nomark
        if mark:
            sp.ecn_sent += 1
            self.dg_marked = true
        if eliciting or len(frames) > 0:
            let rec = {pn: pn, t: self.now, size: len(pkt), eliciting: eliciting, inflight: eliciting or true, frames: rec_frames, acked: false, lost: false, level: sp.level, zrtt: self.in_zrtt, ecn: mark}
            if eliciting:
                sp.last_eliciting = self.now
                self.in_flight += len(pkt)
                sp.sent.append(rec)
            else:
                rec.inflight = false
        return pkt

    func zeros(self, n):
        let z = []
        for i in range(n):
            z.append(0)
        return cat([z])

    func ack_frame(self, sp):
        let rs = sp.ranges
        if len(rs) == 0:
            return nil
        let i = len(rs) - 1
        let largest = rs[i][1]
        let parts = [[2], vi(largest), vi(0), vi(mn(len(rs) - 1, 31)), vi(largest - rs[i][0])]
        let prev_lo = rs[i][0]
        let cnt = 0
        i -= 1
        while i >= 0 and cnt < 31:
            let gap = prev_lo - rs[i][1] - 2
            parts.append(vi(gap))
            parts.append(vi(rs[i][1] - rs[i][0]))
            prev_lo = rs[i][0]
            cnt += 1
            i -= 1
        if sp.ecn_in[0] + sp.ecn_in[1] + sp.ecn_in[2] > 0:
            parts[0] = [3]
            parts.append(vi(sp.ecn_in[0]))
            parts.append(vi(sp.ecn_in[1]))
            parts.append(vi(sp.ecn_in[2]))
        return cat(parts)

    # one datagram of coalesced packets, or nil when there is nothing to send
    func build_datagram(self):
        let parts = []
        let total = 0
        let limit = MAX_DG
        if self.role == "server" and not self.validated:
            limit = mn(limit, 3 * self.bytes_recv - self.bytes_sent)
            if limit < 100:
                return nil
        let initial_eliciting = false
        for lvl in range(3):
            let sp = self.spaces[lvl]
            self.in_zrtt = false
            if sp.keys_w == nil:
                if lvl == 2 and self.role == "client" and self.early_w != nil and not self.closed and not self.zrtt_done:
                    self.in_zrtt = true                    # no 1-RTT keys yet: application data goes out as 0-RTT
                else:
                    continue
            let room = limit - total - (60 if lvl < 2 or self.in_zrtt else 40)
            if room < 30:
                self.in_zrtt = false
                break
            let fr = self.collect(sp, room)
            if fr == nil:
                self.in_zrtt = false
                continue
            let pad = 0
            if self.role == "client" and lvl == 0 and fr[2]:
                initial_eliciting = true
            if self.in_zrtt:
                self.zrtt_used = true
            let pkt = self.make_packet(sp, fr[0], fr[1], 0, fr[2])
            self.in_zrtt = false
            parts.append(pkt)
            total += len(pkt)
        if len(parts) == 0:
            return nil
        if initial_eliciting and total < 1200:
            # pad the whole datagram: re-open the last packet is not possible, so add a padding-only packet at the end of the same space
            let sp = self.spaces[0]
            if self.spaces[1].keys_w != nil and len(parts) > 1:
                pass
            let padpkt = self.make_packet(sp, [cat([[1]])], [["raw", cat([[1]])]], 1200 - total, true)
            parts.append(padpkt)
            total += len(padpkt)
        self.bytes_sent += total
        self.stats.sent += 1
        return cat(parts)

    # frames for one packet: [byte strings, retransmission records, ack-eliciting]; nil when nothing to say
    func collect(self, sp, room):
        let frames = []
        let recs = []
        let used = 0
        let eliciting = false
        if len(sp.ranges) > 0 and sp.ack_due != nil and sp.ack_due <= self.now:
            let a = self.ack_frame(sp)
            if a != nil and len(a) < room:
                frames.append(a)
                used += len(a)
                sp.ack_due = nil
                sp.ack_eliciting_unacked = 0
        # CRYPTO
        while len(sp.cpending) > 0 and room - used > 20:
            let r = sp.cpending[0]
            let off = r[0]
            let take = mn(r[1], room - used - 16)
            if take <= 0:
                break
            let f = cat([[6], vi(off), vi(take), sp.cbuf.slice(off, off + take)])
            frames.append(f)
            used += len(f)
            recs.append(["crypto", off, take])
            eliciting = true
            if take == r[1]:
                sp.cpending.remove_at(0)
            else:
                sp.cpending[0] = [off + take, r[1] - take]
        if sp.level == 2 and not self.closed:
            if self.handshake_done_pending:
                frames.append(cat([[0x1e]]))
                recs.append(["raw", cat([[0x1e]])])
                used += 1
                eliciting = true
                self.handshake_done_pending = false
            let keep = []
            for c in self.ctrl:
                if used + len(c) < room:
                    frames.append(c)
                    recs.append(["raw", c])
                    used += len(c)
                    eliciting = true
                else:
                    keep.append(c)
            self.ctrl = keep
            # STREAM data
            if self.established or self.role == "server" or self.in_zrtt:
                for id in self.order:
                    if room - used < 40:
                        break
                    let st = self.streams[id]
                    if st == nil:
                        continue
                    while room - used > 30:
                        let f = self.stream_frame(st, room - used)
                        if f == nil:
                            break
                        frames.append(f[0])
                        recs.append(f[1])
                        used += len(f[0])
                        eliciting = true
        if sp.probe > 0 and not eliciting:
            if self.can_probe():
                frames.append(cat([[1]]))
                recs.append(["raw", cat([[1]])])
                eliciting = true
            sp.probe -= 1
        elif sp.probe > 0 and eliciting:
            sp.probe -= 1
        if len(frames) == 0:
            return nil
        if eliciting and sp.level == 2 and self.in_flight >= self.cwnd and sp.probe == 0 and not self.closed:
            # congestion limited: only the ACK goes out
            if len(frames) > 0 and not self.only_ack(frames):
                self.unsend(sp, recs, frames)
                return nil
        return [frames, recs, eliciting]

    func can_probe(self):
        return true

    func only_ack(self, frames):
        return len(frames) == 1 and frames[0][0] == 2

    # undo the bookkeeping of frames that were collected but cannot be sent now (congestion window)
    func unsend(self, sp, recs, frames):
        for f in recs:
            let k = f[0]
            if k == "crypto":
                sp.cpending.insert(0, [f[1], f[2]])
            elif k == "stream":
                let st = self.streams[f[1]]
                st.pending.insert(0, [f[2], f[3]])
                if f[4]:
                    st.fin_pending = true
            elif k == "raw":
                self.ctrl.append(f[1])
        # an ACK in the same frame list is simply dropped; it will be re-sent when due
        for f in frames:
            pass

    # the next STREAM frame for a stream within room bytes: [bytes, record] or nil
    func stream_frame(self, st, room):
        let off = nil
        let ln = 0
        if len(st.pending) > 0:
            off = st.pending[0][0]
            ln = st.pending[0][1]
        else:
            # fresh data
            if st.sent_hi < len(st.sbuf):
                off = st.sent_hi
                ln = len(st.sbuf) - off
            elif st.fin_set and not st.fin_pending and st.sent_hi == len(st.sbuf) and false:
                return nil
        let fin = false
        if off == nil:
            if st.fin_pending:
                off = len(st.sbuf)
                ln = 0
            else:
                return nil
        let hdr = 1 + len(vi(st.id)) + len(vi(off)) + 2
        ln = mn(ln, room - hdr)
        if ln < 0 or (ln == 0 and not (st.fin_pending and off + ln == len(st.sbuf))):
            if ln <= 0:
                return nil
        # flow control for new data
        let new_hi = off + ln
        if new_hi > st.sent_hi:
            let allow_stream = st.peer_max - st.sent_hi
            let allow_conn = self.peer_max_data - self.data_sent
            let add = new_hi - st.sent_hi
            let can = mn(add, mn(allow_stream, allow_conn))
            if can < add:
                if can <= 0 and ln > 0 and off >= st.sent_hi:
                    if not (ln == 0):
                        # blocked: ask for more credit once
                        return nil
                ln = ln - (add - can)
                new_hi = off + ln
                if ln <= 0 and not (st.fin_pending and st.fin_set and off == len(st.sbuf)):
                    return nil
        if len(st.pending) > 0:
            let r0 = st.pending[0]
            if ln >= r0[1]:
                st.pending.remove_at(0)
            else:
                st.pending[0] = [off + ln, r0[1] - ln]
        if new_hi > st.sent_hi:
            self.data_sent += new_hi - st.sent_hi
            st.sent_hi = new_hi
        if st.fin_set and off + ln == len(st.sbuf) and (st.fin_pending or true):
            fin = true
        let was_fin_resend = fin
        if fin:
            st.fin_pending = false
        let flags = 0x08 | 0x04 | 0x02 | (1 if fin else 0)
        let f = cat([[flags], vi(st.id), vi(off), vi(ln), st.sbuf.slice(off, off + ln)])
        return [f, ["stream", st.id, off, ln, fin]]

    # ---- the application interface ----
    func stream_open(self, bidi):
        let id = 0
        if bidi:
            if (self.next_bidi >> 2) >= self.peer_max_bidi and self.established:
                return nil
            id = self.next_bidi
            self.next_bidi += 4
        else:
            if (self.next_uni >> 2) >= self.peer_max_uni and self.established:
                return nil
            id = self.next_uni
            self.next_uni += 4
        let st = QStream(id)
        st.local_max = 1048576
        self.streams[id] = st
        self.order.append(id)
        self.init_stream_limits(st)
        return id

    func stream_write(self, id, data, fin):
        let st = self.streams[id]
        if st == nil or st.fin_set:
            fail("cannot write to this stream")
        if len(data) > 0:
            let d = data if type(data) != "string" else sslcore.from_str(data)
            st.pending.append([len(st.sbuf), len(d)]) if false else nil
            st.sbuf = cat([st.sbuf, d])
        if fin:
            st.fin_set = true
            st.fin_pending = true

    # unread bytes of a stream (and clears them)
    func stream_read(self, id):
        let st = self.streams[id]
        if st == nil:
            return nil
        let d = st.rbuf
        st.rbuf = cat([[]])
        return d

    # the peer has finished the stream and everything was read
    func stream_done(self, id):
        let st = self.streams[id]
        if st == nil:
            return false
        return st.final_size != nil and st.rasm.off >= st.final_size and len(st.rbuf) == 0

    func take_readable(self):
        let r = self.readable_set
        self.readable_set = []
        return r

    func update_keys(self):
        let sp = self.spaces[2]
        sp.keys_w = next_keys(sp.keys_w)
        sp.keys_r = next_keys(sp.keys_r)
        self.key_phase = 1 - self.key_phase

