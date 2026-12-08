# HTTP/3 server (RFC 9114): bytes on a client-opened stream of an established QUIC connection (the QUIC layer is real, the frames are the input)
# input: byte 0 = how the stream is opened (0 control stream, 1 other unidirectional, 2 request stream, 3 QPACK encoder stream), the rest is the stream data
import fuzz
import typed
import fs
import sslcore
import sslkey
import sprintssl
import sslx509 as x509
import sslquic
import sslh3

const DIR = "sprintssl/tests/data/ocsp/"
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))
let roots = sprintssl.load_roots(read("ca.pem"))
let T = [0]
func clk():
    return T[0]
func handler(req):
    return {status: 200, headers: [["content-type", "text/plain"]], body: "ok", pushes: [{path: "/p", status: 200, headers: [], body: "x"}]}
func est():
    T[0] = 0
    let cl = sslquic.Connection("client", ["h3"], clk)
    cl.tls.server_name = "interop.test"
    cl.tls.roots = roots
    let sv = sslquic.Connection("server", ["h3"], clk)
    let ds = []
    for d in x509.pem_certs(read("leaf.pem")):
        ds.append(d)
    sv.tls.chain = ds
    sv.tls.server_key = sslkey.load(read("leaf.key"))
    cl.connect()
    for step in range(60):
        for d in cl.poll(T[0]):
            sv.receive(d, T[0] + 10)
        for d in sv.poll(T[0] + 10):
            cl.receive(d, T[0] + 20)
        T[0] += 20
    let hc = sslh3.H3(cl, "client")
    let hs = sslh3.H3(sv, "server", handler)
    hc.start()
    hs.start()
    return [cl, sv, hc, hs]

let st = est()
let count = 0
func step(n):
    for k in range(n):
        for d in st[0].poll(T[0]):
            st[1].receive(d, T[0] + 10)
        for d in st[1].poll(T[0] + 10):
            st[0].receive(d, T[0] + 20)
        T[0] += 20
        st[3].process()
        st[2].process()

func target(arr):
    if len(arr) == 0:
        return nil
    count += 1
    if count % 40 == 0 or st[1].closed:
        st = est()
    let kind = arr[0] & 3
    let data = arr.slice(1)
    try:
        let cl = st[0]
        if kind == 2:
            let s = cl.stream_open(true)
            cl.stream_write(s, data, (arr[0] & 4) != 0)
        else:
            let s = cl.stream_open(false)
            let pre = [0x00] if kind == 0 else ([0x02] if kind == 3 else [0x21])
            cl.stream_write(s, sslcore.concat([pre, data]), false)
        step(3)
    catch e:
        let t = to_string(e)
        if not (t.starts_with("<E") and t.find("Error", 0) < 0):
            return "h3: " .. t
    return nil

fuzz.register(target)
