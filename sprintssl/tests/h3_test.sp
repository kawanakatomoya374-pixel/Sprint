# HTTP/3 client against HTTP/3 server over the in-memory QUIC loopback (virtual clock, optional loss), plus hostile peers
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/h3_test.sp
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import sslquic
import sslh3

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
let T = [0]
func clk():
    return T[0]

func handler(req):
    if req.path == "/echo":
        return {status: 200, headers: [["content-type", "application/octet-stream"], ["x-method", req.method]], body: req.body}
    if req.path == "/big":
        let b = []
        for i in range(300000):
            b.append(i & 255)
        return {status: 200, headers: [], body: sslcore.concat([b])}
    return {status: 404, headers: [], body: "nope"}

class Net:
    let cl = nil
    let sv = nil
    let hc = nil
    let hs = nil
    let n = 0
    let drop = 0
    func init(self, drop):
        self.drop = drop
        self.cl = sslquic.Connection("client", ["h3"], clk)
        self.cl.tls.server_name = "interop.test"
        self.cl.tls.roots = roots
        self.sv = sslquic.Connection("server", ["h3"], clk)
        self.sv.tls.chain = ders("leaf.pem")
        self.sv.tls.server_key = sslkey.load(read("leaf.key"))
        self.hc = sslh3.H3(self.cl, "client")
        self.hs = sslh3.H3(self.sv, "server", handler)
        T[0] = 0
        self.cl.connect()
    func lost(self):
        self.n += 1
        return self.drop != 0 and self.n % self.drop == 0
    func step(self):
        for d in self.cl.poll(T[0]):
            if not self.lost():
                self.sv.receive(d, T[0] + 10)
        self.hs.process()
        for d in self.sv.poll(T[0] + 10):
            if not self.lost():
                self.cl.receive(d, T[0] + 20)
        self.hc.process()
        T[0] += 20
    func get(self, method, path, body):
        for i in range(2000):
            if self.cl.established:
                break
            self.step()
        let sid = self.hc.request(method, "interop.test", path, [["accept", "*/*"]], body)
        for i in range(6000):
            self.step()
            let r = self.hc.response(sid)
            if r != nil:
                return r
        return nil

let net = Net(0)
let r = net.get("GET", "/nothing", nil)
check(r != nil and r.status == 404 and sslcore.to_str(r.body) == "nope", "GET 404")
let payload = []
for i in range(70000):
    payload.append((i * 7) & 255)
let pb = sslcore.concat([payload])
r = net.get("POST", "/echo", pb)
check(r != nil and r.status == 200 and r.headers["x-method"] == "POST" and len(r.body) == 70000 and sslcore.eq(r.body, pb), "POST echo 70000 bytes")
r = net.get("GET", "/big", nil)
check(r != nil and r.status == 200 and len(r.body) == 300000, "300000 byte response")
let n2 = Net(7)
r = n2.get("POST", "/echo", pb)
check(r != nil and r.status == 200 and sslcore.eq(r.body, pb), "POST echo with ~14% loss")
# a peer that sends a header block referencing the dynamic table
let n3 = Net(0)
for i in range(200):
    n3.step()
let sid = n3.cl.stream_open(true)
n3.cl.stream_write(sid, sslcore.unhex("0108" .. "0100d1d7d5c1" .. "c0"), true)
for i in range(100):
    n3.step()
check(n3.sv.closed and n3.sv.close_reason != nil, "dynamic table reference closes the connection")
print(fails == 0)
