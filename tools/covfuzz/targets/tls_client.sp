# the TLS client: one handshake message of the server's flight is replaced by the input (plaintext, before encryption), for TLS 1.3 or 1.2
# input: byte 0 = bit 7 selects TLS 1.2, the low bits the message to replace (modulo the flight length); the rest replaces it
import fuzz
import typed
import fs
import sslcore
import sslkey
import sprintssl
import sslx509 as x509
import ssltls
import coroutine

const DIR = "sprintssl/tests/data/ocsp/"
func read(name):
    return sslcore.to_str(fs.read_bytes(DIR .. name))
let roots = sprintssl.load_roots(read("ca.pem"))
let chain = []
for d in x509.pem_certs(read("leaf.pem")):
    chain.append(d)
let skey = sslkey.load(read("leaf.key"))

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
    try:
        sv.handshake()
    catch e:
        pass
func resume_safe(co):
    if coroutine.status(co) != "dead":
        coroutine.resume(co)

func once(v12, which, repl):
    let c2s = Pipe()
    let s2c = Pipe()
    let ce = End(s2c, c2s)
    let se = End(c2s, s2c)
    let cl = ssltls.Conn("client", ce)
    cl.server_name = "interop.test"
    cl.roots = roots
    let sv = ssltls.Conn("server", se)
    sv.chain = chain
    sv.server_key = skey
    if v12:
        sv.versions = [0x0303]
        cl.versions = [0x0303]
    let cnt = [0]
    sv.fuzz_hook = (b) => hook(cnt, which, repl, b)
    let co = coroutine.create(() => run_server(sv), 60000)
    ce.yield_fn = () => resume_safe(co)
    se.yield_fn = server_yield
    let res = nil
    try:
        cl.handshake()
    catch e:
        let t = to_string(e)
        if not t.starts_with("<ETLS:") and not (t.starts_with("<E") and t.find("Error", 0) < 0):
            res = "tls client: " .. t
    return [res, cnt[0]]
func hook(cnt, which, repl, b):
    cnt[0] += 1
    if cnt[0] - 1 == which:
        return repl
    return b

let n13 = once(false, -1, nil)[1]
let n12 = once(true, -1, nil)[1]

func target(arr):
    if len(arr) == 0:
        return nil
    let v12 = (arr[0] & 128) != 0
    let which = (arr[0] & 127) % (n12 if v12 else n13)
    try:
        return once(v12, which, arr.slice(1))[0]
    catch e:
        return "escaped: " .. to_string(e)

fuzz.register(target)
