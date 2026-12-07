# QUIC connection self-interop over a virtual clock (with loss)
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/quic_conn_test.sp
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import sslquic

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

# drop: function(index) -> bool
func run(drop_every, rounds):
    T[0] = 0
    let cl = sslquic.Connection("client", ["h3"], clk)
    cl.tls.server_name = "interop.test"
    cl.tls.roots = roots
    let sv = sslquic.Connection("server", ["h3"], clk)
    sv.tls.chain = ders("leaf.pem")
    sv.tls.server_key = sslkey.load(read("leaf.key"))
    cl.connect()
    let n = 0
    let sid = nil
    let got = nil
    for step in range(rounds):
        for d in cl.poll(T[0]):
            n += 1
            if drop_every == 0 or n % drop_every != 0:
                sv.receive(d, T[0] + 10)
        for d in sv.poll(T[0] + 10):
            n += 1
            if drop_every == 0 or n % drop_every != 0:
                cl.receive(d, T[0] + 20)
        T[0] += 20
        if cl.established and sid == nil:
            sid = cl.stream_open(true)
            let body = []
            for i in range(50000):
                body.append(i & 255)
            cl.stream_write(sid, sslcore.concat([body]), true)
        if sid != nil:
            let r = sv.stream_read(sid)
            if r != nil and len(r) > 0:
                got = r if got == nil else sslcore.concat([got, r])
            if sv.stream_done(sid) and got != nil and len(got) == 50000:
                break
    return [cl, sv, got]

let r = run(0, 400)
check(r[0].established and r[1].established, "handshake completes")
check(r[2] != nil and len(r[2]) == 50000, "50000 bytes delivered")
let r2 = run(5, 3000)
check(r2[0].established and r2[1].established, "handshake with 20% loss")
check(r2[2] != nil and len(r2[2]) == 50000, "delivery with 20% loss")
print(fails == 0 and "ALL PASS" or "FAILURES: " .. to_string(fails))
