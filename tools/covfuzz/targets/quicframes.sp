# QUIC frames (RFC 9000 19) fed straight into process_payload of an established connection (the AEAD is bypassed)
# input: byte 0 = encryption level (0..2), the rest are the frames. The connection pair is replaced every 500 inputs, so state drift stays bounded.
import fuzz
import typed
import fs
import sslcore
import sslkey
import sprintssl
import sslx509 as x509
import sslquic

const DIR = "sprintssl/tests/data/ocsp/"
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))
let roots = sprintssl.load_roots(read("ca.pem"))
let T = [0]
func clk():
    return T[0]
func est_pair():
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
    return [cl, sv]

let pr = est_pair()
let count = 0
func target(arr):
    if len(arr) == 0:
        return nil
    count += 1
    if count % 500 == 0:
        pr = est_pair()
    let side = pr[arr[0] >> 7]
    let lvl = (arr[0] & 127) % 3
    try:
        side.process_payload(lvl, 1000 + count, arr.slice(1))
    catch e:
        let t = to_string(e)
        if not (t.starts_with("<E") and t.find("Error", 0) < 0):
            return "quic frames: " .. t
    return nil

fuzz.register(target)
