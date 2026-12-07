# mutated ClientHellos against the server: every one must end in an ETLS error or a clean wait, never another kind of exception
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/server_fuzz_test.sp
import fs
import sslcore
import sslkey
import sprintssl
import ssltls

const DIR = "sprintssl/tests/data/interop/"
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))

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
        if len(self.rx.q) == 0:
            throw error("ETLS", "fuzz: no more input")
        return self.rx.q.remove_at(0)

let roots = sprintssl.load_roots(read("root.pem"))
let c2s = Pipe()
let s2c = Pipe()
let cl = ssltls.Conn("client", End(s2c, c2s))
cl.server_name = "interop.test"
cl.roots = roots
try:
    cl.handshake()
catch e:
    pass
let hello = c2s.q[0]
print("captured ClientHello record: " .. to_string(len(hello)) .. " bytes")

let seed = 12345
func rnd(n):
    seed = (seed * 1103515245 + 12345) & 0x7fffffff
    return (seed >> 8) % n

func clamp(i):
    return i if i < len(hello) else len(hello)

let bad = 0
let total = 0
func feed(data):
    total += 1
    let a = Pipe()
    let b = Pipe()
    a.q.append(data)
    let sv = ssltls.Conn("server", End(a, b))
    sv.chain = [sslcore.unhex("00")]
    sv.server_key = sslkey.load(read("ec.key"))
    try:
        sv.handshake()
    catch e:
        if to_string(e).find("ETLS", 0) < 0:
            bad += 1
            print("FAIL non-ETLS: " .. to_string(e))

for i in range(len(hello)):                       # truncations
    feed(hello.slice(0, i))
for i in range(400):                              # byte flips and splices
    let m = hello.slice(0)
    for k in range(1 + rnd(3)):
        m[rnd(len(m))] = rnd(256)
    feed(m)
for i in range(100):                              # inserted or dropped runs
    let at = 5 + rnd(len(hello) - 5)
    feed(sslcore.concat([hello.slice(0, at), [rnd(256), rnd(256)], hello.slice(at)]))
    feed(sslcore.concat([hello.slice(0, at), hello.slice(clamp(at + 1 + rnd(4)))]))
print(to_string(total) .. " mutated hellos, " .. to_string(bad) .. " bad")
print(bad == 0)
