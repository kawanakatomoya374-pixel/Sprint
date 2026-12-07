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
# ---- 0-RTT (RFC 9001 4.6) ----
const TKEY = sslcore.unhex("00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff")
func mk_server(zero_rtt, replay):
    let sv = sslquic.Connection("server", ["h3"], clk)
    sv.tls.chain = ders("leaf.pem")
    sv.tls.server_key = sslkey.load(read("leaf.key"))
    sv.tls.ticket_key = TKEY
    sv.zero_rtt = zero_rtt
    sv.early_replay = replay
    return sv

# one connection; if early is set the client writes `payload` as soon as it has started connecting (before any server reply)
func conn0(session, zero_rtt, replay, drop_every, payload, early):
    T[0] = 0
    let cl = sslquic.Connection("client", ["h3"], clk)
    cl.tls.server_name = "interop.test"
    cl.tls.roots = roots
    cl.session = session
    let sv = mk_server(zero_rtt, replay)
    cl.connect()
    let sid = nil
    if early:
        sid = cl.stream_open(true)
        cl.stream_write(sid, payload, true)
    let n = 0
    let got = nil
    let flight = []
    for step in range(3000):
        for d in cl.poll(T[0]):
            n += 1
            if len(flight) < 4:
                flight.append(d)
            if drop_every == 0 or n % drop_every != 0:
                sv.receive(d, T[0] + 10)
        for d in sv.poll(T[0] + 10):
            n += 1
            if drop_every == 0 or n % drop_every != 0:
                cl.receive(d, T[0] + 20)
        T[0] += 20
        if not early and cl.established and sid == nil:
            sid = cl.stream_open(true)
            cl.stream_write(sid, payload, true)
        if sid != nil:
            let r = sv.stream_read(sid)
            if r != nil and len(r) > 0:
                got = r if got == nil else sslcore.concat([got, r])
            if sv.stream_done(sid) and got != nil and len(got) == len(payload) and len(cl.tls.tickets) > 0:
                break
    return {cl: cl, sv: sv, got: got, sid: sid, flight: flight}

let body = []
for i in range(30000):
    body.append((i * 7) & 255)
let payload = sslcore.concat([body])
let store = {}
let first = conn0(nil, true, store, 0, payload, false)
check(len(first.cl.tls.tickets) > 0, "0-RTT: the first connection yields a ticket")
check(first.cl.tls.tickets[0].max_early == 0xffffffff, "0-RTT: the ticket allows 0xffffffff bytes of early data (RFC 9001 4.6.1)")
let tk = first.cl.tls.tickets[0]
let z = conn0(tk, true, store, 0, payload, true)
check(z.cl.established and z.sv.established, "0-RTT: handshake completes")
check(z.got != nil and sslcore.eq(z.got, payload), "0-RTT: 30000 bytes delivered")
check(z.cl.early_accepted() and z.sv.tls.early_accepted, "0-RTT: both ends report the early data as accepted")
check(z.cl.zrtt_used and z.sv.streams[z.sid].early, "0-RTT: the data traveled in 0-RTT packets and is marked early on the server")
check(z.cl.tls.resumed, "0-RTT: the connection was resumed")
# an attacker replays the recorded first flight to another server that shares the anti-replay store: the early data must be dropped
let rs = mk_server(true, store)
for d in z.flight:
    rs.receive(d, 5)
rs.poll(10)
check(not rs.tls.early_accepted and rs.stream_read(z.sid) == nil, "0-RTT: a replayed ClientHello is not accepted again (anti-replay)")
let rc = mk_server(true, {})
for d in z.flight:
    rc.receive(d, 5)
rc.poll(10)
check(rc.tls.early_accepted and rc.stream_read(z.sid) != nil, "0-RTT: (control) the same flight is accepted by a server with an empty replay store")
let z3 = conn0(first.cl.tls.tickets[0], false, nil, 0, payload, true)
check(z3.got != nil and sslcore.eq(z3.got, payload) and not z3.cl.early_accepted() and z3.cl.tls.resumed, "0-RTT: a server without 0-RTT resumes and takes the data in 1-RTT")
let store2 = {}
let first2 = conn0(nil, true, store2, 0, payload, false)
let zl = conn0(first2.cl.tls.tickets[0], true, store2, 5, payload, true)
check(zl.got != nil and sslcore.eq(zl.got, payload) and zl.cl.established, "0-RTT with 20% loss")
let plain = conn0(nil, true, {}, 0, payload, true)
check(plain.got != nil and sslcore.eq(plain.got, payload) and not plain.cl.early_accepted(), "no ticket: data written early waits for the handshake")
print(fails == 0)
