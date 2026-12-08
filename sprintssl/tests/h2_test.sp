# HTTP/2 client against HTTP/2 server over SprintSSL in memory: requests, bodies, flow control, concurrency, hostile frames, HPACK vectors
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/h2_test.sp
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import ssltls
import sslh2
import sslhpack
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

class Pipe:
    let q = nil
    func init(self):
        self.q = []
class End:
    let rx = nil
    let tx = nil
    let yield_fn = nil
    let persist = false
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
            if len(self.rx.q) == 0 and not self.persist:
                return nil
        return self.rx.q.remove_at(0)

let roots = sprintssl.load_roots(read("ca.pem"))
func server_yield():
    yield nil

func handler(req):
    if req.path == "/echo":
        return {status: 200, headers: [["content-type", "application/octet-stream"], ["x-method", req.method]], body: req.body}
    if req.path == "/big":
        let b = []
        for i in range(2000000):
            b.append(i & 255)
        return {status: 200, headers: [], body: sslcore.concat([b])}
    if req.path == "/hdr":
        return {status: 201, headers: [["x-seen", req.headers["x-test"] ?? "none"], ["set-cookie", "a=1"], ["set-cookie", "b=2"]], body: req.authority .. " " .. req.scheme}
    if req.path == "/boom":
        throw error("EBOOM", "handler failure")
    return {status: 404, headers: [], body: "not found"}

# a connected pair; returns {c: tls client, s: tls server, co: server coroutine, serr}
func pair():
    let c2s = Pipe()
    let s2c = Pipe()
    let ce = End(s2c, c2s)
    let se = End(c2s, s2c)
    se.persist = true
    let cl = ssltls.Conn("client", ce)
    cl.server_name = "interop.test"
    cl.roots = roots
    cl.alpn = ["h2", "http/1.1"]
    let sv = ssltls.Conn("server", se)
    sv.chain = ders("leaf.pem")
    sv.server_key = sslkey.load(read("leaf.key"))
    sv.alpn = ["h2", "http/1.1"]
    let errbox = [nil, nil]
    let co = coroutine.create(() => run_server(sv, errbox), 60000)
    ce.yield_fn = () => coroutine.resume(co)
    se.yield_fn = server_yield
    cl.handshake()
    return {c: cl, s: sv, co: co, err: errbox}
func run_server(sv, errbox):
    try:
        sv.handshake()
        errbox[1] = sslh2.Server(sv, handler).serve()
    catch e:
        errbox[0] = to_string(e)

let p = pair()
check(p.c.negotiated_alpn == "h2", "ALPN h2 negotiated")
let h = sslh2.Client(p.c)
let r = h.request("GET", "interop.test", "/hdr", [["x-test", "hello"]])
check(r.status == 201 and r.headers["x-seen"] == "hello" and sslcore.to_str(r.body) == "interop.test https", "GET with headers")
check(r.headers["set-cookie"] == "a=1, b=2", "repeated headers are joined")
r = h.request("POST", "interop.test", "/echo", [], "hello body")
check(r.status == 200 and sslcore.to_str(r.body) == "hello body" and r.headers["x-method"] == "POST", "POST echo")
r = h.request("HEAD", "interop.test", "/echo")
check(r.status == 200 and len(r.body) == 0, "HEAD has no body")
r = h.request("GET", "interop.test", "/nothing")
check(r.status == 404 and sslcore.to_str(r.body) == "not found", "404")
r = h.request("GET", "interop.test", "/boom")
check(r.status == 500, "a failing handler gives 500")
let a = h.submit("POST", "interop.test", "/echo", [], "first")
let b = h.submit("POST", "interop.test", "/echo", [], "second")
let c3 = h.submit("GET", "interop.test", "/hdr", [])
let rc = h.wait(c3)
let rb = h.wait(b)
let ra = h.wait(a)
check(sslcore.to_str(ra.body) == "first" and sslcore.to_str(rb.body) == "second" and rc.status == 201, "three concurrent streams collected out of order")
let big = []
for i in range(1500000):
    big.append((i * 7) & 255)
let bigb = sslcore.concat([big])
r = h.request("POST", "interop.test", "/echo", [], bigb)
check(r.status == 200 and sslcore.eq(r.body, bigb), "1.5 MB upload echoed back (flow control both ways)")
r = h.request("GET", "interop.test", "/big")
let okbig = len(r.body) == 2000000
if okbig:
    okbig = r.body[0] == 0 and r.body[1999999] == (1999999 & 255) and r.body[256] == 0
check(okbig, "2 MB download")
check(h.ping(), "PING")
h.close()
check(p.err[0] == nil or p.err[0].find("closed", 0) >= 0, "the server ends cleanly after the client closes " .. to_string(p.err[0]))

# hostile peers: raw frames after the preface
func hostile(name, make, code):
    let q = pair()
    let h2 = sslh2.Client(q.c)
    q.c.write(make())
    let ok = false
    let got = nil
    try:
        for i in range(6):
            h2.pump(500)
    catch e:
        got = to_string(e)
    check(h2.goaway != nil and h2.goaway[1] == code, name .. " (GOAWAY " .. to_string(h2.goaway) .. ", " .. to_string(got) .. ")")
func fr(type, flags, sid, payload):
    let n = len(payload)
    return sslcore.concat([[(n >> 16) & 255, (n >> 8) & 255, n & 255, type, flags, (sid >> 24) & 255, (sid >> 16) & 255, (sid >> 8) & 255, sid & 255], payload])
hostile("DATA on stream 0", () => fr(0, 0, 0, [1, 2]), 1)
hostile("HEADERS on stream 0", () => fr(1, 5, 0, [0x82]), 1)
hostile("a 20000-byte frame", () => fr(0, 0, 1, sslcore.concat([sslcore.random(20000)])), 6)
hostile("SETTINGS with a bad length", () => fr(4, 0, 0, [1, 2, 3]), 6)
hostile("WINDOW_UPDATE of zero on the connection", () => fr(8, 0, 0, [0, 0, 0, 0]), 1)
hostile("PING with the wrong size", () => fr(6, 0, 0, [1, 2, 3]), 6)
hostile("HPACK garbage in HEADERS", () => fr(1, 5, 1, [0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff]), 9)
hostile("RST_STREAM on an idle stream", () => fr(3, 0, 3, [0, 0, 0, 8]), 1)

# HPACK vectors and round trips
let d = sslhpack.Decoder(4096, 65536)
let l1 = d.decode(sslcore.unhex("828684418cf1e3c2e5f23a6ba0ab90f4ff"))
check(l1[3][0] == ":authority" and l1[3][1] == "www.example.com", "RFC 7541 C.4.1")
let l2 = d.decode(sslcore.unhex("828684be5886a8eb10649cbf"))
check(l2[4][0] == "cache-control" and l2[4][1] == "no-cache", "RFC 7541 C.4.2 (dynamic table)")
let l3 = d.decode(sslcore.unhex("828785bf408825a849e95ba97d7f8925a849e95bb8e8b4bf"))
check(l3[4][0] == "custom-key" and l3[4][1] == "custom-value", "RFC 7541 C.4.3")
let rt = [[":status", "200"], ["x-long", "the quick brown fox jumps over the lazy dog 0123456789"], ["cookie", "a=b"]]
check(to_string(d.decode(sslhpack.encode(rt))) == to_string(rt), "encoder / decoder round trip")
# found by coverage-guided fuzzing: a trailer block with an empty header name raised IndexError instead of a stream error
class RawTls:
    let q = nil
    func init(self, data):
        self.q = [data]
    func read(self, max, ms):
        if len(self.q) == 0:
            return []
        return self.q.remove_at(0)
    func write(self, b):
        return nil
    func close(self):
        return nil
let crash = sslcore.unhex("505249202a20485454502f322e300d0a0d0a534d0d0a0d0a00000004000000000000000d01f7ffffff013a8701017805022f610f100174000004030100000001626f647900000004000000000000000d01f7ffffff013a300000000000000000022f61")
let sv0 = sslh2.Server(RawTls(crash), (req) => {status: 200, headers: [], body: "ok"})
sv0.timeout = 10
let kind0 = "none"
try:
    sv0.serve(10)
catch e:
    kind0 = to_string(e)
check(kind0.find("IndexError", 0) < 0, "empty header name in trailers is not an IndexError (" .. kind0 .. ")")
print(fails == 0)
