# SprintSSL handshake and bulk-transfer speed, client and server both in this process over in-memory pipes (the same arrangement as bearssl_bench.c)
#   sprint run --allow-read=sprintssl --allow-clock tools/bench_tls/sprintssl_bench.sp [VERSION 12|13] [HANDSHAKES]
import fs
import time
import sys
import coroutine
import sslcore
import sprintssl
import sslx509 as x509
import ssltls
import sslkey

const DIR = "sprintssl/tests/data/interop/"
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))
let ver = 12
let N = 20
if len(sys.args) > 0:
    ver = to_int(sys.args[0])
if len(sys.args) > 1:
    N = to_int(sys.args[1])
let roots = sprintssl.load_roots(read("root.pem"))
let chain = []
for d in x509.pem_certs(read("ec.pem")):
    chain.append(d)
let key = sslkey.load(read("ec.key"))

class Pipe:
    let q = nil
    func init(self):
        self.q = []
class End:
    let rx = nil
    let tx = nil
    let yield_fn = nil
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
        return self.rx.q.remove_at(0)
func server_yield():
    yield nil
func run_server(sv):
    sv.handshake()
    while true:
        let d = sv.read(65536, 1000)
        if d == nil:
            continue
        if len(d) == 0:
            break
        sv.write(d)

func pair():
    let c2s = Pipe()
    let s2c = Pipe()
    let ce = End(s2c, c2s)
    let se = End(c2s, s2c)
    let cl = ssltls.Conn("client", ce)
    cl.server_name = "interop.test"
    cl.roots = roots
    let sv = ssltls.Conn("server", se)
    sv.chain = chain
    sv.server_key = key
    if ver == 12:
        cl.versions = [0x0303]
        sv.versions = [0x0303]
        cl.offer = [0xc02b]
        sv.server_suites = [0xc02b]
        cl.groups = [23]
        sv.groups = [23]
    else:
        cl.versions = [0x0304]
        sv.versions = [0x0304]
        cl.offer = [4865]
        sv.server_suites = [4865]
        cl.groups = [23]
        sv.groups = [23]
    let co = coroutine.create(() => run_server(sv), 60000)
    ce.yield_fn = () => coroutine.resume(co)
    se.yield_fn = server_yield
    return [cl, sv, co]

let t0 = time.monotonic()
let last = nil
for i in range(N):
    last = pair()
    last[0].handshake()
    last[0].close()
let dt = time.monotonic() - t0
print("handshake (client + server, TLS 1." .. (to_string(ver - 10)) .. ", ECDHE P-256, ECDSA P-256, AES-128-GCM): " .. to_string(dt / N * 1000) .. " ms each, " .. to_string(N / dt) .. " /s")

# bulk: 8 MiB written by the client, echoed back by the server: 16 MiB of record processing in each direction pair
let BULK = to_int(sys.args[2]) if len(sys.args) > 2 else 8 * 1024 * 1024
let p = pair()
let cl = p[0]
cl.handshake()
let chunk = sslcore.random(16000)
let total = 0
let t1 = time.monotonic()
while total < BULK:
    cl.write(chunk)
    let got = 0
    while got < len(chunk):
        let r = cl.read(65536, 1000)
        got += len(r)
    total += len(chunk)
let dt2 = time.monotonic() - t1
print("bulk (client write + server read + server write + client read, 4 record passes per byte): " .. to_string(total / dt2 / 1048576) .. " MiB/s of payload")
