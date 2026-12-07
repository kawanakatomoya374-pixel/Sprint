# stapled OCSP responses (TLS 1.3 certificate extension and TLS 1.2 CertificateStatus) checked by the client; SHA-1 vectors
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/ocsp_test.sp
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import ssltls
import sslocsp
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

let roots = sprintssl.load_roots(read("ca.pem"))

func server_yield():
    yield nil

# one connection; cfg(client, server) configures. Returns {c, s, err, got}
func connect(cfg):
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
    cfg(cl, sv)
    let srv_err = [nil]
    let co = coroutine.create(() => run_server(sv, srv_err), 60000)
    ce.yield_fn = () => coroutine.resume(co)
    se.yield_fn = server_yield
    let r = {c: cl, s: sv, err: nil, got: nil, serr: srv_err}
    try:
        cl.handshake()
        cl.write(sslcore.from_str("ping"))
        r.got = sslcore.to_str(cl.read(100, 1000))
    catch e:
        r.err = to_string(e)
    return r

func run_server(sv, errbox):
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
        errbox[0] = to_string(e)

const NOW = sprintssl.unix_time([2026, 6, 1, 12, 0, 0])

func run(name, resp, mode, want_ok, v12 = false, why = nil):
    let r = connect((c, s) => cfg(c, s, resp, mode, v12))
    let good = (r.err == nil and r.got == "ping") if want_ok else (r.err != nil and (why == nil or r.err.find(why, 0) >= 0))
    check(good, name .. (" (" .. to_string(r.err) .. ")" if r.err != nil else ""))
func cfg(c, s, resp, mode, v12):
    c.now = NOW
    c.ocsp = mode
    if resp != nil:
        s.ocsp_staple = fs.read_bytes(DIR .. resp)
    if v12:
        s.versions = [0x0303]

for v12 in [false, true]:
    let t = " (TLS 1.2)" if v12 else " (TLS 1.3)"
    run("good staple" .. t, "good.der", "require", true, v12)
    run("good staple, SHA-256 CertID" .. t, "good256.der", "require", true, v12)
    run("delegated responder" .. t, "delegated.der", "require", true, v12)
    run("no staple, check only" .. t, nil, "check", true, v12)
    run("no staple, not asked" .. t, nil, nil, true, v12)
    run("bad staple ignored when not asked" .. t, "revoked.der", nil, true, v12)
    run("no staple, required" .. t, nil, "require", false, v12, "stapled no OCSP")
    run("revoked" .. t, "revoked.der", "check", false, v12, "revoked")
    run("expired response" .. t, "expired.der", "check", false, v12, "expired")
    run("response for another certificate" .. t, "wrong_cert.der", "check", false, v12, "does not cover")
    run("rogue responder" .. t, "rogue.der", "check", false, v12, "signature")
    run("corrupt signature" .. t, "badsig.der", "check", false, v12)

let vec = to_string(sslcore.to_str(fs.read_bytes(DIR .. "sha1_vectors.txt"))).split("\n")
let lens = [0, 1, 55, 56, 64, 200]
for i in range(len(lens)):
    let m = []
    for j in range(lens[i]):
        m.append(j & 255)
    check(sslcore.hex(sslocsp.sha1(m)) == vec[i], "SHA-1 of " .. to_string(lens[i]) .. " bytes")
print(fails == 0)
