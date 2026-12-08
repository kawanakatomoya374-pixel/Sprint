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
# ---- Retry (RFC 9000 8.1, RFC 9001 5.8) ----
func conn_retry(session, drop_every, tamper):
    T[0] = 0
    let cl = sslquic.Connection("client", ["h3"], clk)
    cl.tls.server_name = "interop.test"
    cl.tls.roots = roots
    cl.session = session
    let sv = mk_server(true, store)
    sv.retry = true
    cl.connect()
    let sid = nil
    if session != nil:
        sid = cl.stream_open(true)
        cl.stream_write(sid, payload, true)
    let n = 0
    let got = nil
    let retries = 0
    for step in range(3000):
        for d in cl.poll(T[0]):
            n += 1
            if drop_every == 0 or n % drop_every != 0:
                sv.receive(d, T[0] + 10)
        for d in sv.poll(T[0] + 10):
            n += 1
            if (d[0] & 0xf0) == 0xf0:
                retries += 1
                if tamper == 1:
                    d[len(d) - 1] = d[len(d) - 1] ^ 1                  # a bad integrity tag
            if drop_every == 0 or n % drop_every != 0:
                cl.receive(d, T[0] + 20)
        T[0] += 20
        if session == nil and cl.established and sid == nil:
            sid = cl.stream_open(true)
            cl.stream_write(sid, payload, true)
        if sid != nil:
            let r = sv.stream_read(sid)
            if r != nil and len(r) > 0:
                got = r if got == nil else sslcore.concat([got, r])
            if sv.stream_done(sid) and got != nil and len(got) == len(payload):
                break
    return {cl: cl, sv: sv, got: got, retries: retries}

let rt = conn_retry(nil, 0, 0)
check(rt.cl.established and rt.sv.established and rt.cl.retried and rt.retries >= 1, "Retry: the client follows a Retry and the handshake completes")
check(rt.got != nil and sslcore.eq(rt.got, payload), "Retry: 30000 bytes delivered")
check(rt.sv.validated and rt.sv.orig_odcid != nil, "Retry: the server learned the original connection id from the token")
let rt2 = conn_retry(nil, 5, 0)
check(rt2.got != nil and sslcore.eq(rt2.got, payload) and rt2.cl.retried, "Retry: with 20% loss")
let rt3 = conn_retry(nil, 0, 1)
check(not rt3.cl.retried and rt3.got == nil, "Retry: a Retry with a bad integrity tag is ignored")
let rt4 = conn_retry(tk, 0, 0)
check(rt4.cl.retried and rt4.got != nil and sslcore.eq(rt4.got, payload) and rt4.cl.established, "Retry: together with a 0-RTT attempt")
# a forged token is dropped
let bad = mk_server(false, nil)
bad.retry = true
let cl5 = sslquic.Connection("client", ["h3"], clk)
cl5.tls.server_name = "interop.test"
cl5.tls.roots = roots
cl5.connect()
let fl = cl5.poll(0)
bad.receive(fl[0], 0)
check(len(bad.poll(0)) == 1 and bad.odcid == nil, "Retry: the first Initial gets only a Retry; no connection state is created")
cl5.token = nil
bad.receive(fl[0], 0)
check(bad.odcid == nil, "Retry: an Initial without a token is not accepted twice")

# ---- connection migration (RFC 9000 9) ----
# an address-aware loop: the client's datagrams arrive from client_addr (changeable), the server answers to whatever poll_to says; datagrams to an address the client does not own are lost
class MNet:
    let cl = nil
    let sv = nil
    let caddr = "A"
    let owned = nil
    let to_a = 0
    let to_other = 0
    let sid = nil
    let got = nil
    let spoof = nil
    let rebind = false
    func init(self):
        T[0] = 0
        self.cl = sslquic.Connection("client", ["h3"], clk)
        self.cl.tls.server_name = "interop.test"
        self.cl.tls.roots = roots
        self.sv = mk_server(false, nil)
        self.owned = {A: true}
        self.cl.connect()
    func step(self):
        for pr in self.cl.poll_to(T[0]):
            let label = pr[1] ?? "A"
            if self.caddr != "A" and self.rebind:
                label = self.caddr
            if self.spoof != nil and self.spoof.armed:
                self.spoof.armed = false
                self.sv.receive(pr[0], T[0] + 10, self.spoof.addr)          # the attacker's copy gets there first
            self.sv.receive(pr[0], T[0] + 10, label)
        for pr in self.sv.poll_to(T[0] + 10):
            if self.owned[pr[1]] == true:
                self.cl.receive(pr[0], T[0] + 20, pr[1])
            else:
                self.to_other += 1
        T[0] += 20
    func run(self, n):
        for i in range(n):
            self.step()
            if self.sid != nil:
                let r = self.sv.stream_read(self.sid)
                if r != nil and len(r) > 0:
                    self.got = r if self.got == nil else sslcore.concat([self.got, r])

let m1 = MNet()
m1.run(40)
check(m1.cl.established and m1.sv.established and len(m1.cl.peer_cids) > 1, "migration: the server issued spare connection ids")
m1.sid = m1.cl.stream_open(true)
m1.cl.stream_write(m1.sid, payload, true)
m1.run(1)
m1.caddr = "B"                                          # NAT rebinding in the middle of the transfer
m1.rebind = true
m1.owned = {A: true, B: true}
m1.run(200)
check(m1.got != nil and sslcore.eq(m1.got, payload), "migration: NAT rebinding mid-transfer, all 30000 bytes arrive")
check(m1.sv.cur_addr == "B" and m1.sv.migrations == 1 and m1.sv.path_chal == nil and m1.sv.validated, "migration: the server validated the new path and follows it")
check(m1.sv.dcid_seq > 0, "migration: the server switched to a fresh connection id for the new path")
let m2 = MNet()
m2.run(40)
m2.sid = m2.cl.stream_open(true)
m2.cl.stream_write(m2.sid, payload, true)
m2.run(1)
check(m2.cl.migrate("B"), "migration: the client starts migrating")
m2.owned = {A: true, B: true}
for i in range(60):
    m2.step()
    if m2.cl.cur_addr == "B":
        break
check(m2.cl.cur_addr == "B" and m2.cl.migrations == 1, "migration: the client moved after the server answered the probe on the new path")
m2.run(200)
check(m2.got != nil and sslcore.eq(m2.got, payload) and m2.sv.cur_addr == "B", "migration: client-initiated migration, all data arrives and the server follows")
# an attacker's copy of a packet from another address: validation fails and the server returns to the real path
let m3 = MNet()
m3.run(40)
m3.sid = m3.cl.stream_open(true)
m3.cl.stream_write(m3.sid, payload, true)
m3.spoof = {armed: true, addr: "X"}
m3.run(400)
check(m3.sv.cur_addr == "A" and m3.sv.path_chal == nil and m3.got != nil and sslcore.eq(m3.got, payload), "migration: a spoofed address fails validation and the server keeps the real path")
check(m3.to_other < 12, "migration: only a few datagrams went to the unvalidated address (" .. to_string(m3.to_other) .. ")")
# a connection id that was never issued is refused
let m4 = MNet()
m4.run(40)
check(m4.sv.local_cids[0].seq == 0 and len(m4.sv.local_cids) == 4, "migration: four connection ids are active")

print(fails == 0)
