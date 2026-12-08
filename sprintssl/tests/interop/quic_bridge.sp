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
let TKEY = sslcore.unhex("00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff")
let replay = {}
let zrtt = mode == "zrtt"
let chain = []
let skey = nil
let roots = nil
if role == "server":
    for d in x509.pem_certs(sslcore.to_str(fs.read_bytes(a))):
        chain.append(d)
    skey = sslkey.load(sslcore.to_str(fs.read_bytes(b)))
else:
    roots = sprintssl.load_roots(sslcore.to_str(fs.read_bytes(a)))
func mk_conn(session):
    let k = sslquic.Connection(role, ["h3"], clk)
    if role == "server":
        k.tls.chain = chain
        k.tls.server_key = skey
        k.retry = mode == "retry"
        k.ecn = mode == "ecn"
        if mode == "pref":
            k.preferred = {ip4: [127, 0, 0, 1], port4: to_int(host)}
        if zrtt:
            k.tls.ticket_key = TKEY
            k.zero_rtt = true
            k.early_replay = replay
    else:
        k.tls.server_name = host
        k.tls.roots = roots
        k.ecn = mode == "ecn"
        if session != nil:
            k.session = session
        k.connect()
    return k
let c = mk_conn(nil)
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

let mig_started = [false]
func pump():
    if role == "client" and mode == "migrate" and c.established and not mig_started[0] and c.cur_addr != nil:
        mig_started[0] = c.migrate("B")
    if h3 != nil:
        pump_h3()
        return nil
    if role == "client" and sid == nil and (c.established or c.session != nil):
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
            if c.session != nil:
                print("EARLY " .. to_string(c.early_accepted()))
    emit()

func emit():
    if h3 != nil:
        print("DYN " .. to_string(h3.qenc.table.count()) .. " " .. to_string(h3.qenc.known) .. " " .. to_string(h3.qdec.table.count()))
    for pr in c.poll_to(T[0]):
        print("W " .. sslcore.hex(pr[0]) .. " " .. (pr[1] if pr[1] != nil else "-") .. " " .. to_string(pr[2]))
    print("MIG " .. to_string(c.migrations))
    print("ECN " .. c.ecn_state .. " " .. to_string(c.stats.ce))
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
    if parts[0] == "X":
        # next connection of a 0-RTT run: a client resumes with the ticket of the previous one
        let sess = nil
        if role == "client" and len(c.tls.tickets) > 0:
            sess = c.tls.tickets[0]
        T[0] = to_int(parts[1])
        c = mk_conn(sess)
        sid = nil
        acc = {}
        done = false
        reported[0] = false
        print("TICKET " .. to_string(sess != nil))
        pump()
        continue
    T[0] = to_int(parts[1])
    if parts[0] == "R":
        c.receive(sslcore.unhex(parts[2]), T[0], (parts[3] if parts[3] != "-" else nil) if len(parts) > 3 else nil, to_int(parts[4]) if len(parts) > 4 else 0, parts[5] if len(parts) > 5 else nil)
    c.take_pending() if false else nil
    pump()
    if c.closed and done and not zrtt:
        break
