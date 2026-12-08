# writes seed inputs for the covfuzz targets: sprint run --allow-read=sprintssl --allow-write=build/covfuzz tools/covfuzz/seeds.sp
import fs
import sslcore
import sslhpack
import sslqpack
import ssltls

const OUT = "build/covfuzz/corpus/"
func put(t, n, b):
    fs.write_bytes(OUT .. t .. "/" .. n, b)

let hdrs = [[":method", "GET"], [":scheme", "https"], [":authority", "example.com"], [":path", "/x"], ["user-agent", "fuzz"], ["cookie", "a=b"]]
put("hpack", "s0", sslhpack.encode(hdrs))
let q = sslqpack.encode(hdrs)
put("qpack", "s0", sslcore.concat([[0], q]))
let enc = sslqpack.Encoder()
enc.configure(4096, 16)
let blk = enc.encode(hdrs, 0)
let ed = enc.take_out()
put("qpack", "s1", sslcore.concat([[1], ed, blk]))

func f(t, flags, sid, body):
    return sslcore.concat([[(len(body) >> 16) & 255, (len(body) >> 8) & 255, len(body) & 255, t, flags], [(sid >> 24) & 127, (sid >> 16) & 255, (sid >> 8) & 255, sid & 255], body])
let hp = sslhpack.encode([[":method", "POST"], [":scheme", "https"], [":authority", "x"], [":path", "/a"], ["content-type", "t"]])
put("h2", "s0", sslcore.concat([sslcore.from_str("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"), f(4, 0, 0, []), f(1, 4, 1, hp), f(0, 1, 1, sslcore.from_str("body")), f(8, 0, 0, [0, 0, 255, 255]), f(6, 0, 0, [1, 2, 3, 4, 5, 6, 7, 8])]))

# a real ClientHello record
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
        throw error("ETLS", "seed: stop")
let c2s = Pipe()
let cl = ssltls.Conn("client", End(Pipe(), c2s))
cl.server_name = "interop.test"
try:
    cl.handshake()
catch e:
    pass
put("clienthello", "s0", c2s.q[0])
let cl2 = ssltls.Conn("client", End(Pipe(), c2s))
c2s.q = []
cl2.server_name = "interop.test"
cl2.versions = [0x0303]
try:
    cl2.handshake()
catch e:
    pass
put("clienthello", "s1", c2s.q[0])

# QUIC frames: PADDING, PING, ACK, CRYPTO, NEW_TOKEN, STREAM, MAX_DATA, NEW_CONNECTION_ID, CONNECTION_CLOSE
put("quicframes", "s0", [2, 0, 1, 2, 0, 0, 0, 0, 0, 6, 0, 4, 1, 2, 3, 4, 8, 0, 9, 0x0a, 2, 5, 0x1c, 0, 0, 0])
put("quicframes", "s1", [2, 0x10, 0x20, 0x0b, 0x12, 0x1c, 0x1d, 0x1e, 0x40, 0x07, 0, 0, 5, 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0])
print("seeds written")
