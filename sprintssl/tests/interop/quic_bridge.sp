# QUIC endpoint driven by interop_quic.py over stdin/stdout. stdin header: role (client|server), chain pem, key pem (server) / root pem (client), host.
# Then lines: "R <ms> <hex>" (datagram arrived), "P <ms>" (time passed). After each: "W <hex>" per datagram to send, then "N <next timeout ms or -1>".
# Echo app: a bidi stream is answered with "echo:" + its bytes (server); the client sends "hello" * 1000 on one stream and prints "RESULT <len>".
import fs
import io
import sslcore
import sprintssl
import sslquic
import sslh3
import sslkey
import sslx509 as x509

let role = io.read_line().trim()
let a = io.read_line().trim()
let b = io.read_line().trim()
let host = io.read_line().trim()
let mode = io.read_line().trim()
let T = [0]
func clk():
    return T[0]
let c = sslquic.Connection(role, ["h3"], clk)
if role == "server":
    let chain = []
    for d in x509.pem_certs(sslcore.to_str(fs.read_bytes(a))):
        chain.append(d)
    c.tls.chain = chain
    c.tls.server_key = sslkey.load(sslcore.to_str(fs.read_bytes(b)))
else:
    c.tls.server_name = host
    c.tls.roots = sprintssl.load_roots(sslcore.to_str(fs.read_bytes(a)))
    c.connect()
func h3_handler(req):
    if req.path == "/echo":
        return {status: 200, headers: [["content-type", "application/octet-stream"], ["x-method", req.method]], body: req.body}
    return {status: 200, headers: [["content-type", "text/plain"]], body: "hello from SprintSSL h3"}
let h3 = nil
if mode == "h3":
    h3 = sslh3.H3(c, role, h3_handler if role == "server" else nil)
let sid = nil
let acc = {}
let done = false
let reported = [false]
func pump_h3():
    h3.process()
    if role == "client" and c.established and sid == nil:
        let body = []
        for i in range(30000):
            body.append(65 + (i % 26))
        sid = h3.request("POST", host, "/echo", [["content-type", "text/plain"]], sslcore.concat([body]))
    if role == "client" and sid != nil and not done:
        let r = h3.response(sid)
        if r != nil:
            done = true
            print("RESULT " .. to_string(r.status) .. " " .. to_string(len(r.body)) .. " " .. to_string(r.headers["x-method"]))
    emit()

func pump():
    if h3 != nil:
        pump_h3()
        return nil
    if role == "client" and c.established and sid == nil:
        sid = c.stream_open(true)
        let body = []
        for i in range(5000):
            body.append(104 + (i % 5))
        c.stream_write(sid, sslcore.concat([body]), true)
    for id in c.take_readable():
        let r = c.stream_read(id)
        if r != nil and len(r) > 0:
            acc[id] = r if acc[id] == nil else sslcore.concat([acc[id], r])
        if role == "server" and (id & 3) == 0 and c.stream_done(id) and acc[id] != nil:
            c.stream_write(id, sslcore.concat([sslcore.from_str("echo:"), acc[id]]), true)
            acc[id] = nil
        if role == "client" and id == sid and c.stream_done(id) and not done:
            done = true
            print("RESULT " .. to_string(len(acc[id])))
    emit()

func emit():
    for dg in c.poll(T[0]):
        print("W " .. sslcore.hex(dg))
    if c.closed and not reported[0]:
        reported[0] = true
        print("ERR " .. to_string(c.close_reason))
    let nt = c.next_timeout()
    print("N " .. ("-1" if nt == nil else to_string(to_int(nt) + 1)))
    io.flush()

pump()
while true:
    let l = io.read_line()
    if l == nil:
        break
    l = l.trim()
    let parts = l.split(" ")
    T[0] = to_int(parts[1])
    if parts[0] == "R":
        c.receive(sslcore.unhex(parts[2]), T[0])
    c.take_pending() if false else nil
    pump()
    if c.closed and done:
        break
