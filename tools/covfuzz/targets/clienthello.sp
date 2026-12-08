# the TLS server: whatever arrives as the first flight (a ClientHello record, then anything). Every failure must be an ETLS error.
import fuzz
import typed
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
    func init(self, rx, tx):
        self.rx = rx
        self.tx = tx
    func send(self, b):
        self.tx.q.append(b)
    func recv(self, max, ms):
        if len(self.rx.q) == 0:
            throw error("ETLS", "fuzz: no more input")
        return self.rx.q.remove_at(0)

let key = sslkey.load(read("ec.key"))
let chain = [sslcore.unhex("00")]

func target(arr):
    let a = Pipe()
    let b = Pipe()
    a.q.append(arr)
    let sv = ssltls.Conn("server", End(a, b))
    sv.chain = chain
    sv.server_key = key
    try:
        sv.handshake()
    catch e:
        if to_string(e).find("ETLS", 0) < 0:
            return "clienthello: " .. to_string(e)
    return nil

fuzz.register(target)
