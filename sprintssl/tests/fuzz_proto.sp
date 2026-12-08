# Protocol fuzzing: one message of a real handshake is mutated (bit flips, truncation, insertion, duplication, drop) in each direction, for TLS 1.3 / 1.2 / 1.0,
# every QUIC datagram of a handshake plus data is mutated, and QPACK / HPACK input is mutated. Every failure must be a clean ETLS error (or a silent drop), never
# another kind of exception; a stuck run is caught by the coroutine budget.
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/fuzz_proto.sp [ROUNDS [SEED]]
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import ssltls
import sslquic
import sslqpack
import sslhpack
import coroutine

const DIR = "sprintssl/tests/data/ocsp/"
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))
func ders(name):
    let out = []
    for d in x509.pem_certs(read(name)):
        out.append(d)
    return out
let roots = sprintssl.load_roots(read("ca.pem"))

let seed = 20260101
let ROUNDS = 3
import sys
import table
if len(sys.args) > 0:
    ROUNDS = to_int(sys.args[0])
if len(sys.args) > 1:
    seed = to_int(sys.args[1])
func rnd(n):
    seed = (seed * 1103515245 + 12345) & 0x7fffffff
    return (seed >> 8) % n

let bad = 0
let total = 0
let wrapped = 0
let kinds = {}
func clean(e):
    let t = to_string(e)
    let kk = t.slice(0, 40 if len(t) > 40 else len(t))
    kinds[kk] = (kinds[kk] if kinds[kk] != nil else 0) + 1
    if t.starts_with("<ETLS: malformed handshake message (") or t.starts_with("<ETLS: unreadable certificate: <"):
        wrapped += 1                  # a parser ran off the end of a message: mapped to a clean ETLS failure by design
        return true
    return t.starts_with("<E") and t.find("Error", 0) < 0
func report(what, e):
    bad += 1
    print("FAIL " .. what .. ": " .. to_string(e))

func mutate(b):
    let m = b.slice(0)
    let k = rnd(6)
    if len(m) == 0:
        return [rnd(256)]
    if k <= 1:
        for i in range(1 + rnd(3)):
            m[rnd(len(m))] = rnd(256)
        return m
    if k == 2:
        return m.slice(0, rnd(len(m)))
    if k == 3:
        let at = rnd(len(m))
        return sslcore.concat([m.slice(0, at), [rnd(256), rnd(256), rnd(256)], m.slice(at)])
    if k == 4:
        let at = rnd(len(m))
        let to = at + 1 + rnd(8)
        return sslcore.concat([m.slice(0, at), m.slice(to if to < len(m) else len(m))])
    m[rnd(len(m))] ^= 1 << rnd(8)
    return m

# ---- TLS ----
class Pipe:
    let q = nil
    func init(self):
        self.q = []
class End:
    let rx = nil
    let tx = nil
    let yield_fn = nil
    let count = 0
    let target = -1
    let mode = 0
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
        self.count += 1
        if self.count - 1 == self.target:
            if self.mode == 0:
                return mutate(d)
            if self.mode == 1:
                self.rx.q.insert(0, d)       # duplicate
            else:
                return self.recv(max, ms)    # drop
        return d
func server_yield():
    yield nil
func run_server(sv, box):
    try:
        sv.handshake()
        while true:
            let d = sv.read(65536, 1000)
            if d == nil:
                continue
            if len(d) == 0:
                break
            sv.write(d)
    catch e:
        box[0] = to_string(e)

func resume_safe(co):
    if coroutine.status(co) != "dead":
        coroutine.resume(co)

func hs_hook(cnt, target, b):
    cnt[0] += 1
    if cnt[0] - 1 == target:
        return mutate(b)
    return b

func tls_once(versions, to_client, target, mode):
    let c2s = Pipe()
    let s2c = Pipe()
    let ce = End(s2c, c2s)
    let se = End(c2s, s2c)
    let cl = ssltls.Conn("client", ce)
    cl.server_name = "interop.test"
    cl.roots = roots
    let sv = ssltls.Conn("server", se)
    sv.chain = ders("leaf.pem")
    sv.server_key = sslkey.load(read("leaf.key"))
    sv.versions = versions
    if versions[len(versions) - 1] < 0x0303:
        cl.versions = versions
        sv.legacy = true
        cl.legacy = true
    if to_client:
        ce.target = target
        ce.mode = mode
    else:
        se.target = target
        se.mode = mode
    if target >= 0 and mode == 3:          # mutate the plaintext handshake message (before it is encrypted) instead of the wire bytes
        let cnt = [0]
        let hook = (b) => hs_hook(cnt, target, b)
        if to_client:
            sv.fuzz_hook = hook
        else:
            cl.fuzz_hook = hook
    let box = [nil]
    let co = coroutine.create(() => run_server(sv, box), 60000)
    ce.yield_fn = () => resume_safe(co)
    se.yield_fn = server_yield
    try:
        cl.handshake()
        cl.write(sslcore.from_str("ping"))
        cl.read(100, 1000)
    catch e:
        if not clean(e):
            report("TLS client side", e)
    if box[0] != nil and not clean(box[0]):
        report("TLS server side", box[0])
    return [ce.count, se.count]

func tls_fuzz(name, versions):
    let base = tls_once(versions, true, -1, 0)
    for dir in [true, false]:
        let n = base[0] if dir else base[1]
        for k in range(n):
            for r in range(ROUNDS):
                for mode in [0, 3, 3, 3, 1, 2]:
                    total += 1
                    tls_once(versions, dir, k, mode)
    print("tls " .. name .. ": messages " .. to_string(base))
tls_fuzz("1.3", [0x0304, 0x0303])
tls_fuzz("1.2", [0x0303])

# ---- QUIC: mutate datagrams in both directions of a whole transfer ----
let T = [0]
func clk():
    return T[0]
func quic_once(rate):
    T[0] = 0
    let cl = sslquic.Connection("client", ["h3"], clk)
    cl.tls.server_name = "interop.test"
    cl.tls.roots = roots
    let sv = sslquic.Connection("server", ["h3"], clk)
    sv.tls.chain = ders("leaf.pem")
    sv.tls.server_key = sslkey.load(read("leaf.key"))
    cl.connect()
    let sid = nil
    let n = 0
    for step in range(120):
        for d in cl.poll(T[0]):
            n += 1
            sv.receive(mutate(d) if rate > 0 and rnd(rate) == 0 else d, T[0] + 10)
        for d in sv.poll(T[0] + 10):
            n += 1
            cl.receive(mutate(d) if rate > 0 and rnd(rate) == 0 else d, T[0] + 20)
        T[0] += 20
        if cl.established and sid == nil:
            sid = cl.stream_open(true)
            cl.stream_write(sid, sslcore.from_str("hello quic fuzz"), true)
        if sid != nil:
            sv.stream_read(sid)
    return n
for r in range(ROUNDS * 40):
    total += 1
    try:
        quic_once(2 + rnd(6))
    catch e:
        report("QUIC", e)
print("quic done")


# ---- QUIC frame parsing: random frames straight into process_payload of an established connection (bypasses the AEAD) ----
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
const FTYPES = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 0x30, 0x31, 0x1e, 0x40, 0x3f]
func rand_frames():
    let out = []
    for i in range(1 + rnd(4)):
        out.append(FTYPES[rnd(len(FTYPES))])
        for j in range(rnd(24)):
            out.append(rnd(256) if rnd(3) > 0 else rnd(4))
    return out
let pr = nil
let fr = nil
let pn_base = 1000
for r in range(ROUNDS * 300):
    total += 1
    if r % 25 == 0:
        pr = est_pair()
    let target = pr[r % 2]
    pn_base += 1
    try:
        fr = rand_frames()
        target.process_payload(2 if rnd(4) > 0 else rnd(2), pn_base, fr)
    catch e:
        let t = to_string(e)
        if not (t.starts_with("<E") and t.find("Error", 0) < 0):
            report("quic frames", t .. " " .. sslcore.hex(fr) .. " lvl")
        else:
            let kk = t.slice(0, 40 if len(t) > 40 else len(t))
            kinds[kk] = (kinds[kk] if kinds[kk] != nil else 0) + 1
print("quic frames done")


let h3closed = 0
# ---- HTTP/3: random frames on request, control and QPACK streams of a server ----
import sslh3
func h3_handler(req):
    return {status: 200, headers: [["content-type", "text/plain"]], body: "ok", pushes: [{path: "/p", status: 200, headers: [], body: "x"}]}
const H3T = [0, 1, 1, 1, 3, 4, 5, 7, 0x0d, 0x21, 0x0e, 2, 6]
func h3_bytes(headers_ok):
    let out = []
    for i in range(1 + rnd(4)):
        let t = H3T[rnd(len(H3T))]
        let body = []
        if t == 1 and headers_ok and rnd(2) == 0:
            body = mutate(sslqpack.encode([[":method", "POST"], [":scheme", "https"], [":authority", "x"], [":path", "/a"]]))
        else:
            for j in range(rnd(20)):
                body.append(rnd(256) if rnd(3) > 0 else rnd(8))
        out.append(t)
        out.append(len(body) if rnd(8) > 0 else rnd(70))
        for x in body:
            out.append(x)
    return out
for r in range(ROUNDS * 60):
    total += 1
    let pr2 = est_pair()
    let hc = sslh3.H3(pr2[0], "client")
    let hs = sslh3.H3(pr2[1], "server", h3_handler)
    try:
        hc.start()
        hs.start()
        let cl = pr2[0]
        let ctl = cl.stream_open(false)
        cl.stream_write(ctl, sslcore.concat([[0x00], [4, 0], h3_bytes(false)]), false)
        for k in range(1 + rnd(3)):
            let u = cl.stream_open(false)
            cl.stream_write(u, sslcore.concat([[rnd(8)], h3_bytes(false)]), rnd(2) == 0)
            let b = cl.stream_open(true)
            cl.stream_write(b, sslcore.concat([h3_bytes(true)]), rnd(2) == 0)
        for step in range(10):
            for d in pr2[0].poll(T[0]):
                pr2[1].receive(d, T[0] + 10)
            for d in pr2[1].poll(T[0] + 10):
                pr2[0].receive(d, T[0] + 20)
            T[0] += 20
            hs.process()
            hc.process()
        if pr2[1].closed:
            h3closed += 1
    catch e:
        if not clean(e):
            report("h3", e)
print("h3: " .. to_string(h3closed) .. " of " .. to_string(ROUNDS * 60) .. " server connections ended in a close")


# ---- HTTP/2: random frames into a server through a stand-in for the TLS connection ----
import sslh2
class FakeTls:
    let q = nil
    func init(self, data):
        self.q = [data]
    func read(self, max, ms):
        if len(self.q) == 0:
            return [] if rnd(2) == 0 else nil
        return self.q.remove_at(0)
    func write(self, b):
        return nil
    func close(self):
        return nil
func h2_frame(t, flags, sid, body):
    return sslcore.concat([[(len(body) >> 16) & 255, (len(body) >> 8) & 255, len(body) & 255, t, flags], [(sid >> 24) & 127, (sid >> 16) & 255, (sid >> 8) & 255, sid & 255], body])
func h2_session():
    let hp = sslhpack.encode([[":method", "POST"], [":scheme", "https"], [":authority", "x"], [":path", "/a"], ["content-type", "t"]])
    let out = [sslcore.from_str("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"), h2_frame(4, 0, 0, []), h2_frame(1, 4, 1, hp), h2_frame(0, 1, 1, sslcore.from_str("body")), h2_frame(8, 0, 0, [0, 0, 255, 255]), h2_frame(6, 0, 0, [1, 2, 3, 4, 5, 6, 7, 8])]
    return sslcore.concat(out)
const h2ok = h2_session()
for r in range(ROUNDS * 500):
    total += 1
    let m = mutate(h2ok)
    if rnd(3) == 0:
        m = mutate(m)
    let sv = sslh2.Server(FakeTls(m), (req) => {status: 200, headers: [], body: "ok"})
    sv.timeout = 10
    try:
        sv.serve(10)
    catch e:
        let t = to_string(e)
        let kk = "h2 " .. t.slice(0, 36 if len(t) > 36 else len(t))
        kinds[kk] = (kinds[kk] if kinds[kk] != nil else 0) + 1
        if not (t.starts_with("<E") and t.find("Error", 0) < 0) and t.find("closed", 0) < 0 and t.find("timeout", 0) < 0:
            report("h2", t .. " " .. sslcore.hex(m))
print("h2 done")

# ---- QPACK / HPACK ----
let hdrs = [[":method", "GET"], [":scheme", "https"], [":authority", "example.com"], [":path", "/x"], ["user-agent", "fuzz"], ["cookie", "a=b"]]
let plain = sslqpack.encode(hdrs)
for r in range(ROUNDS * 800):
    total += 1
    try:
        sslqpack.decode(mutate(plain))
    catch e:
        if not clean(e):
            report("qpack.decode", e)
let hd = sslhpack.Decoder(4096, 65536)
let m = nil
let hplain = sslhpack.encode(hdrs)
for r in range(ROUNDS * 800):
    total += 1
    try:
        m = mutate(hplain)
        sslhpack.Decoder(4096, 65536).decode(m)
    catch e:
        if not clean(e):
            report("hpack.decode", to_string(e) .. " " .. sslcore.hex(m))
let enc = sslqpack.Encoder()
let dec = sslqpack.Decoder(4096, 16)
enc.configure(4096, 16)
let blk = enc.encode(hdrs, 0)
let edata = enc.take_out()
for r in range(ROUNDS * 800):
    total += 1
    let d2 = sslqpack.Decoder(4096, 16)
    try:
        d2.encoder_data(mutate(edata))
        d2.decode_section(mutate(blk), 0, 65536)
    catch e:
        if not clean(e):
            report("qpack.Decoder", e)
if len(sys.args) > 2:
    for k in table.keys(kinds):
        print("  " .. to_string(kinds[k]) .. " " .. k)
print(to_string(wrapped) .. " parser overruns were mapped to ETLS")
print(to_string(total) .. " mutated runs, " .. to_string(bad) .. " bad")
print(bad == 0)
