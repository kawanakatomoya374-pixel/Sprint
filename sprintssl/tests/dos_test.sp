# Resource-exhaustion checks: hostile input must be refused with a bounded amount of work and memory. Run with a small heap so unbounded growth fails:
#   sprint run --max-heap 128M --allow-read=sprintssl/tests sprintssl/tests/dos_test.sp
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import ssltls
import sslquic
import sslh2
import sslhpack
import sslqpack
import coroutine

const DIR = "sprintssl/tests/data/ocsp/"
let fails = 0
func check(ok, what):
    print(("ok   " if ok else "FAIL ") .. what)
    if not ok:
        fails += 1
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))
func ders(name):
    let out = []
    for d in x509.pem_certs(read(name)):
        out.append(d)
    return out
let roots = sprintssl.load_roots(read("ca.pem"))
func refused(f):
    try:
        f()
    catch e:
        let t = to_string(e)
        return t.starts_with("<E") and t.find("Error", 0) < 0
    return false
func u16(v):
    return [(v >> 8) & 255, v & 255]

# ---- TLS: a handshake message that announces 16 MB must not be buffered ----
class Pipe:
    let q = nil
    func init(self):
        self.q = []
class End:
    let rx = nil
    let tx = nil
    let got = 0
    func init(self, rx, tx):
        self.rx = rx
        self.tx = tx
    func send(self, b):
        self.tx.q.append(b)
    func recv(self, max, ms):
        if len(self.rx.q) == 0:
            throw error("ETLS", "dos: no more input")
        let d = self.rx.q.remove_at(0)
        self.got += len(d)
        return d
func server_with(records):
    let a = Pipe()
    let b = Pipe()
    for r in records:
        a.q.append(r)
    let sv = ssltls.Conn("server", End(a, b))
    sv.chain = ders("leaf.pem")
    sv.server_key = sslkey.load(read("leaf.key"))
    return sv
func hs_record(body):
    return sslcore.concat([[22, 3, 1], u16(len(body)), body])
let recs = [hs_record(sslcore.concat([[1, 0xff, 0xff, 0xff], [0, 0]]))]
for i in range(2000):
    recs.append(hs_record(sslcore.concat([[0], [7, 7, 7, 7, 7, 7, 7, 7]])))
let sv = server_with(recs)
let consumed = 0
let hs_ok = refused(() => sv.handshake())
check(hs_ok, "TLS: a 16 MB handshake message length is refused")
check(sv.io.got < 20000, "TLS: and refused early (" .. to_string(sv.io.got) .. " bytes read)")

# many zero-length handshake records must not spin forever
let zr = []
for i in range(50000):
    zr.append(hs_record([]))
let sv2 = server_with(zr)
check(refused(() => sv2.handshake()), "TLS: 50000 empty handshake records end in an error")
check(sv2.io.got < 50000 * 5, "TLS: without reading all of them forever (" .. to_string(sv2.io.got) .. " bytes)")

# ---- QUIC ----
let T = [0]
func clk():
    return T[0]
func est_pair():
    T[0] = 0
    let cl = sslquic.Connection("client", ["h3"], clk)
    cl.tls.server_name = "interop.test"
    cl.tls.roots = roots
    let sv = sslquic.Connection("server", ["h3"], clk)
    sv.tls.chain = ders("leaf.pem")
    sv.tls.server_key = sslkey.load(read("leaf.key"))
    cl.connect()
    for step in range(60):
        for d in cl.poll(T[0]):
            sv.receive(d, T[0] + 10)
        for d in sv.poll(T[0] + 10):
            cl.receive(d, T[0] + 20)
        T[0] += 20
    return [cl, sv]
func vi(v):
    if v < 64:
        return [v]
    if v < 16384:
        return [0x40 | (v >> 8), v & 255]
    if v < 1073741824:
        return [0x80 | (v >> 24), (v >> 16) & 255, (v >> 8) & 255, v & 255]
    return [0xc0 | (v >> 56), (v >> 48) & 255, (v >> 40) & 255, (v >> 32) & 255, (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255]
let pr = est_pair()
check(pr[0].established and pr[1].established, "QUIC: pair established")
# a million 1-byte CRYPTO fragments at distinct out-of-order offsets
let pn = 5000
let died = false
let sent = 0
for i in range(300000):
    pn += 1
    try:
        pr[1].process_payload(2, pn, sslcore.concat([[6], vi(100 + 2 * i), [1], [0xaa]]))
        sent += 1
    catch e:
        died = true
        break
check(died or pr[1].closed, "QUIC: 1-byte out-of-order CRYPTO fragments are cut off (after " .. to_string(sent) .. ")")
check(sent <= 1100, "QUIC: with a small fragment budget (" .. to_string(sent) .. " fragments accepted)")
# the same for one stream: credit is limited by flow control, but the fragment count is not
let pr2 = est_pair()
let sid = pr2[0].stream_open(true)
pr2[0].stream_write(sid, [1], false)
for step in range(10):
    for d in pr2[0].poll(T[0]):
        pr2[1].receive(d, T[0] + 10)
    for d in pr2[1].poll(T[0] + 10):
        pr2[0].receive(d, T[0] + 20)
    T[0] += 20
let sent2 = 0
let died2 = false
for i in range(300000):
    pn += 1
    try:
        pr2[1].process_payload(2, pn, sslcore.concat([[0x0e], vi(sid), vi(10 + 2 * i), vi(1), [0xbb]]))
        sent2 += 1
    catch e:
        died2 = true
        break
check(died2 or pr2[1].closed, "QUIC: 1-byte out-of-order STREAM fragments are cut off (after " .. to_string(sent2) .. ")")
check(sent2 <= 1100, "QUIC: stream fragment budget (" .. to_string(sent2) .. " accepted)")
# opening far more streams than the limit allows
let pr3 = est_pair()
let opened = 0
let died3 = false
for i in range(5000):
    pn += 1
    try:
        pr3[1].process_payload(2, pn, sslcore.concat([[0x0a], vi(4 * i), [1], [0xcc]]))
        opened += 1
    catch e:
        died3 = true
        break
check(died3 or pr3[1].closed, "QUIC: streams beyond the limit are refused (after " .. to_string(opened) .. ")")
check(opened <= 1100, "QUIC: stream count stays near the advertised limit (" .. to_string(opened) .. ")")
# NEW_CONNECTION_ID flood
let pr4 = est_pair()
let ncid = 0
for i in range(200):
    pn += 1
    try:
        pr4[1].process_payload(2, pn, sslcore.concat([[0x18], vi(100 + i), [0], [8], [1, 2, 3, 4, 5, 6, 7, i & 255], [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]]))
        ncid += 1
    catch e:
        break
check(ncid <= 12, "QUIC: NEW_CONNECTION_ID flood is cut off (" .. to_string(ncid) .. " accepted)")

# ---- HTTP/2 ----
class FakeTls:
    let q = nil
    let wrote = 0
    func init(self, data):
        self.q = data
    func read(self, max, ms):
        if len(self.q) == 0:
            return []
        return self.q.remove_at(0)
    func write(self, b):
        self.wrote += len(b)
        return nil
    func close(self):
        return nil
func frame(t, flags, sid, body):
    return sslcore.concat([[(len(body) >> 16) & 255, (len(body) >> 8) & 255, len(body) & 255, t, flags], [(sid >> 24) & 127, (sid >> 16) & 255, (sid >> 8) & 255, sid & 255], body])
const PREFACE = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"
func h2_run(frames, label, max_ok_frames):
    let parts = [sslcore.from_str(PREFACE), frame(4, 0, 0, [])]
    for f in frames:
        parts.append(f)
    let ft = FakeTls(parts)
    let srv = sslh2.Server(ft, (req) => {status: 200, headers: [], body: "ok"})
    srv.timeout = 10
    let ended = false
    try:
        srv.serve(10)
    catch e:
        ended = true
    check(ended, "H2: " .. label .. " ends the connection")
    check(len(ft.q) > 0, "H2: " .. label .. " is cut off before all frames are read (" .. to_string(len(frames) - len(ft.q) + 2) .. " of " .. to_string(len(frames)) .. ")")
let pings = []
for i in range(30000):
    pings.append(frame(6, 0, 0, [1, 2, 3, 4, 5, 6, 7, 8]))
h2_run(pings, "a PING flood", 0)
let sets = []
for i in range(30000):
    sets.append(frame(4, 0, 0, []))
h2_run(sets, "a SETTINGS flood", 0)
let hp = sslhpack.encode([[":method", "GET"], [":scheme", "https"], [":authority", "x"], [":path", "/"]])
let resets = []
for i in range(20000):
    resets.append(frame(1, 5, 1 + 2 * i, hp))
    resets.append(frame(3, 0, 1 + 2 * i, [0, 0, 0, 8]))
h2_run(resets, "rapid reset (HEADERS + RST_STREAM)", 0)
let junk = []
for i in range(16000):
    junk.append(0x82)
let conts = [frame(1, 0, 1, junk)]
for i in range(200):
    conts.append(frame(9, 0, 1, junk))
h2_run(conts, "a CONTINUATION flood (3 MB of header block)", 0)
# an HPACK bomb: one literal header with a name of 4 KB inserted again and again
let bomb = []
let nm = []
for i in range(2000):
    nm.append(97 + (i % 26))
for i in range(60):
    bomb.append(0x40)
    bomb.append(127)
    bomb.append(0x80 | 81)
    bomb.append(14)
    for x in nm:
        bomb.append(x)
    bomb.append(1)
    bomb.append(97)
let hb = sslcore.concat([[0x82, 0x87, 0x84, 0x41, 1, 120], bomb])
let heads = [frame(1, 5, 1, hb)]
let ft3 = FakeTls([sslcore.from_str(PREFACE), frame(4, 0, 0, []), heads[0]])
let srv3 = sslh2.Server(ft3, (req) => {status: 200, headers: [], body: "ok"})
srv3.timeout = 10
let ok3 = true
try:
    srv3.serve(10)
catch e:
    ok3 = to_string(e).find("Error", 0) < 0
check(ok3, "H2: an HPACK dynamic-table bomb is handled without internal errors")

# ---- QPACK ----
let dec = sslqpack.Decoder(4096, 16)
let ins = []
for i in range(3000):
    ins.append(0x40 | 7)       # Insert with literal name, 7-byte name
    for c in range(7):
        ins.append(97 + c)
    ins.append(100)            # 100-byte value
    for c in range(100):
        ins.append(98)
let used = 0
let q_ok = true
try:
    dec.encoder_data(sslcore.concat([ins]))
catch e:
    q_ok = to_string(e).find("Error", 0) < 0
check(q_ok, "QPACK: a stream of table insertions beyond the capacity is evicted or refused cleanly")

# ---- TLS record layer: floods of records that carry no data ----
class Pipe2:
    let q = nil
    func init(self):
        self.q = []
class End2:
    let rx = nil
    let tx = nil
    let yield_fn = nil
    let got = 0
    func init(self, rx, tx):
        self.rx = rx
        self.tx = tx
    func send(self, b):
        self.tx.q.append(b)
    func recv(self, max, ms):
        while len(self.rx.q) == 0:
            if self.yield_fn == nil:
                return nil
            self.yield_fn()
            if len(self.rx.q) == 0:
                return nil
        let d = self.rx.q.remove_at(0)
        self.got += len(d)
        return d
func server_yield2():
    yield nil
func srv_hs2(sv):
    sv.handshake()
for ver in [0x0304, 0x0303]:
    let c2s = Pipe2()
    let s2c = Pipe2()
    let ce = End2(s2c, c2s)
    let se = End2(c2s, s2c)
    let cl = ssltls.Conn("client", ce)
    cl.server_name = "interop.test"
    cl.roots = roots
    let sv = ssltls.Conn("server", se)
    sv.chain = ders("leaf.pem")
    sv.server_key = sslkey.load(read("leaf.key"))
    sv.versions = [ver]
    let co = coroutine.create(() => srv_hs2(sv), 60000)
    ce.yield_fn = () => coroutine.resume(co)
    se.yield_fn = server_yield2
    cl.handshake()
    while coroutine.status(co) != "dead":
        coroutine.resume(co)
    for kind in ["empty app records", "warning alerts", "key updates"]:
        for i in range(100000):
            if kind == "empty app records":
                cl.send_record(23, [])
            elif kind == "warning alerts":
                cl.send_record(21, [1, 90])
            else:
                if ver == 0x0304:
                    cl.send_record(22, [24, 0, 0, 1, 0])
                else:
                    cl.send_record(23, [])
        let before = se.got
        let res = refused(() => sv.read(100, 10))
        check(res, "TLS " .. ("1.3" if ver == 0x0304 else "1.2") .. ": " .. kind .. " flood is cut off")
        check(se.got - before < 100 * 40, "TLS " .. ("1.3" if ver == 0x0304 else "1.2") .. ": " .. kind .. " flood reads a bounded amount (" .. to_string(se.got - before) .. " bytes)")
print(fails == 0)
