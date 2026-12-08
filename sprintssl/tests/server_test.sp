# the TLS server of ssltls against the TLS client of ssltls, in memory: protocol versions, key kinds, groups, HelloRetryRequest, resumption, client certificates, exporter, key log
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/server_test.sp
import fs
import sslcore
import sslx509 as x509
import sslkey
import sprintssl
import sslech
import ssltls
import coroutine

const DIR = "sprintssl/tests/data/interop/"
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

let roots = sprintssl.load_roots(read("root.pem"))
let client_roots = sprintssl.load_roots(read("clientca.pem"))
const TKEY = sslcore.unhex("00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff")

func server_yield():
    yield nil

# one connection; cfg(client, server) configures. Returns {c, s, err, got}
func connect(cfg):
    let c2s = Pipe()
    let s2c = Pipe()
    let ce = End(s2c, c2s)
    let se = End(c2s, s2c)
    let cl = ssltls.Conn("client", ce)
    cl.server_name = "interop.test"
    cl.roots = roots
    let sv = ssltls.Conn("server", se)
    sv.chain = ders("ec.pem")
    sv.server_key = sslkey.load(read("ec.key"))
    cfg(cl, sv)
    let srv_err = [nil]
    let co = coroutine.create(() => run_server(sv, srv_err), 60000)
    ce.yield_fn = () => coroutine.resume(co)
    se.yield_fn = server_yield
    let r = {c: cl, s: sv, err: nil, got: nil, serr: srv_err}
    try:
        cl.handshake()
        cl.write(sslcore.from_str("ping"))
        let got = ""
        while len(got) < 4:                       # (TLS 1.0 splits application data 1/n-1, so the echo can come in two records)
            got = got .. sslcore.to_str(cl.read(100, 1000))
        r.got = got
    catch e:
        r.err = to_string(e)
    return r

func run_server(sv, errbox):
    try:
        sv.handshake()
        while true:
            let d = sv.read(65536, 1000)
            if d == nil:
                continue
            if len(d) == 0:
                break
            sv.write(d)
    catch e:
        errbox[0] = to_string(e)

func ok(name, cfg, version = nil, suite = nil):
    let r = connect(cfg)
    let good = r.err == nil and r.got == "ping"
    if good and version != nil:
        good = r.c.version_name() == version and r.s.version_name() == version
    if good and suite != nil:
        good = r.c.suite.name == suite
    check(good, name .. (" (" .. to_string(r.err) .. ")" if r.err != nil else ""))
    return r
func refused(name, cfg):
    let r = connect(cfg)
    check(r.err != nil, name .. ": " .. to_string(r.err))

ok("TLS 1.3 EC server, defaults", (c, s) => nil, "TLS 1.3")
ok("TLS 1.2 only", (c, s) => set12(c, s), "TLS 1.2")
func set12(c, s):
    s.versions = [0x0303]
ok("TLS 1.3 ECDSA P-384 key", (c, s) => nil, "TLS 1.3")
for suite in [4865, 4866, 4867]:
    ok("TLS 1.3 suite " .. to_string(suite), (c, s) => pin(c, s, suite), "TLS 1.3")
func pin(c, s, suite):
    c.offer = [suite]
for suite in [0xc02b, 0xc02c, 0xcca9]:
    ok("TLS 1.2 ECDSA suite " .. to_string(suite), (c, s) => pin(c, s, suite), "TLS 1.2")
func rsa(c, s):
    s.chain = ders("rsa.pem")
    s.server_key = sslkey.load(read("rsa.key"))
ok("TLS 1.3 RSA key (RSA-PSS)", rsa, "TLS 1.3")
# opt-in legacy: TLS 1.0 / 1.1 / 1.2 with AES-CBC and HMAC-SHA1
func legacy(c, s, ver, suite, rsa_key):
    if rsa_key:
        rsa(c, s)
    c.offer = [suite]
    c.min_version = 0x0301
    s.versions = [ver]
    s.server_suites = [suite]
for ver in [0x0301, 0x0302, 0x0303]:
    let nm = "TLS 1.0" if ver == 0x0301 else ("TLS 1.1" if ver == 0x0302 else "TLS 1.2")
    for suite in [0xc009, 0xc00a]:
        ok(nm .. " CBC ECDSA suite " .. to_string(suite), (c, s) => legacy(c, s, ver, suite, false), nm)
    for suite in [0xc013, 0xc014]:
        ok(nm .. " CBC RSA suite " .. to_string(suite), (c, s) => legacy(c, s, ver, suite, true), nm)
func legacy_big(c, s):
    legacy(c, s, 0x0301, 0xc013, true)
refused("TLS 1.0 server, default client (min_version 1.2)", (c, s) => legacy_off(c, s))
func legacy_off(c, s):
    legacy(c, s, 0x0301, 0xc009, false)
    c.min_version = 0x0303
refused("TLS 1.1 server requiring a client certificate, client has none", (c, s) => legacy_ca(c, s))
func legacy_ca(c, s):
    legacy(c, s, 0x0302, 0xc009, false)
    s.client_auth = "require"
    s.client_roots = client_roots
ok("TLS 1.2 RSA key", (c, s) => rsa12(c, s), "TLS 1.2")
func rsa12(c, s):
    rsa(c, s)
    c.offer = [0xc02f, 0xc030, 0xcca8]
for suite in [0xc02f, 0xc030, 0xcca8]:
    ok("TLS 1.2 RSA suite " .. to_string(suite), (c, s) => rsa_suite(c, s, suite), "TLS 1.2")
func rsa_suite(c, s, suite):
    rsa(c, s)
    c.offer = [suite]
func edkey(c, s):
    s.chain = ders("ed.pem")
    s.server_key = sslkey.load(read("ed.key"))
ok("TLS 1.3 Ed25519 key", edkey, "TLS 1.3")
ok("TLS 1.2 Ed25519 key", (c, s) => ed12(c, s), "TLS 1.2")
func ed12(c, s):
    edkey(c, s)
    c.offer = [0xc02b]
for g in [23, 24, 29]:
    ok("TLS 1.3 group " .. to_string(g), (c, s) => group(c, s, g), "TLS 1.3")
func group(c, s, g):
    s.groups = [g]
func pq(c, s):
    c.pq = true
func pq_only(c, s):
    c.pq = true
    s.groups = [0x11ec]
func pq_hrr(c, s):
    c.pq = true
    s.groups = [29]
func hybrid(name, cfg, want):
    let r = connect(cfg)
    check(r.err == nil and r.got == "ping" and r.c.kx_group == want and r.s.kx_group == want, name .. " (" .. to_string(r.c.kx_group) .. ", " .. to_string(r.err) .. ")")
func cc(c, s):
    c.cert_compress = true
    s.cert_compress = true
func cc_client_only(c, s):
    c.cert_compress = true
func cc_12(c, s):
    cc(c, s)
    s.versions = [0x0303]
let rcc = ok("TLS 1.3 compressed certificate (RFC 8879)", cc, "TLS 1.3")
check(rcc.c.cert_was_compressed and rcc.s.cert_was_compressed, "the chain really travelled compressed")
func cc_alg1(c, s):
    cc(c, s)
    s.cert_send_algs = [1]
func cc_alg2(c, s):
    cc(c, s)
    s.cert_send_algs = [2]
func cc_alg3(c, s):
    cc(c, s)
    s.cert_send_algs = [3]
for a in [1, 2, 3]:
    rcc = ok("compressed certificate, server sends algorithm " .. to_string(a), [cc_alg1, cc_alg2, cc_alg3][a - 1], "TLS 1.3")
    check(rcc.c.cert_alg_used == a and rcc.s.cert_alg_used == a, "algorithm " .. to_string(a) .. " was used (" .. to_string(rcc.c.cert_alg_used) .. ")")
rcc = ok("compression offered, server without it", cc_client_only, "TLS 1.3")
check(not rcc.c.cert_was_compressed, "server without compression sends it plain")
ok("TLS 1.2 ignores certificate compression", cc_12, "TLS 1.2")
hybrid("X25519MLKEM768 hybrid key exchange", pq, 0x11ec)
hybrid("hybrid-only server", pq_only, 0x11ec)
hybrid("hybrid client, server without it (HelloRetryRequest to X25519)", pq_hrr, 29)
hybrid("plain client keeps X25519", (c, s) => nil, 29)
func hyb_srv(c, s):
    s.groups = [0x11ec]
refused("a plain client against a hybrid-only server", hyb_srv)
ok("TLS 1.2 with a hybrid-offering client", (c, s) => pq12(c, s), "TLS 1.2")
func pq12(c, s):
    c.pq = true
    s.versions = [0x0303]
func p521(c, s):
    c.roots = sprintssl.load_roots(sslcore.to_str(fs.read_bytes("sprintssl/tests/data/p521/ca.pem")))
    s.chain = x509.pem_certs(sslcore.to_str(fs.read_bytes("sprintssl/tests/data/p521/leaf521.pem")))
    s.server_key = sslkey.load(sslcore.to_str(fs.read_bytes("sprintssl/tests/data/p521/leaf521.key")))
func p521_g(c, s):
    p521(c, s)
    s.groups = [25]
func p521_12(c, s):
    p521_g(c, s)
    s.versions = [0x0303]
func p521_256(c, s):
    p521(c, s)
    s.chain = x509.pem_certs(sslcore.to_str(fs.read_bytes("sprintssl/tests/data/p521/leaf256.pem")))
    s.server_key = sslkey.load(sslcore.to_str(fs.read_bytes("sprintssl/tests/data/p521/leaf256.key")))
ok("P-521 certificate and key (TLS 1.3)", p521, "TLS 1.3")
ok("P-521 key exchange group (TLS 1.3)", p521_g, "TLS 1.3")
ok("P-521 certificate, P-521 key exchange (TLS 1.2)", p521_12, "TLS 1.2")
ok("P-256 certificate signed by a P-521 CA", p521_256, "TLS 1.3")
ok("TLS 1.3 HelloRetryRequest (the server insists on P-384)", (c, s) => group(c, s, 24), "TLS 1.3")
ok("TLS 1.2 P-384", (c, s) => g12(c, s), "TLS 1.2")
func g12(c, s):
    s.groups = [24]
    c.offer = [0xc02b]
refused("a server with no group in common", (c, s) => nogroup(c, s))
func nogroup(c, s):
    s.groups = [99]
refused("a TLS 1.3 only server and a TLS 1.2 only client", (c, s) => only(c, s))
func only(c, s):
    s.versions = [0x0304]
    c.offer = [0xc02b]
ok("ALPN is negotiated (TLS 1.3)", (c, s) => alpn(c, s))
func alpn(c, s):
    c.alpn = ["h2", "http/1.1"]
    s.alpn = ["http/1.1"]
let ra = connect((c, s) => alpn(c, s))
check(ra.c.negotiated_alpn == "http/1.1" and ra.s.negotiated_alpn == "http/1.1", "ALPN result on both ends")
func alpn12(c, s):
    alpn(c, s)
    c.offer = [0xc02b]
let ra2 = connect((c, s) => alpn12(c, s))
check(ra2.c.negotiated_alpn == "http/1.1", "ALPN result on both ends (TLS 1.2)")

# resumption: tickets issued by the server, the client presents them on the next connection
func tickets(c, s):
    s.ticket_key = TKEY
let first = connect((c, s) => tickets(c, s))
check(first.err == nil and len(first.c.tickets) > 0, "the server issues a ticket (TLS 1.3)")
let saved = first.c.tickets[0]
func resume(c, s):
    tickets(c, s)
    c.session = saved
let second = connect((c, s) => resume(c, s))
check(second.err == nil and second.c.resumed and second.s.resumed and second.got == "ping", "TLS 1.3 resumption")
# Encrypted Client Hello
let ech_sk = sslcore.random(32)
let ech_cfg = sslech.make_config(7, sslcore.x25519_base(ech_sk), "interop.test", 48)
let ech_list = sslech.make_list([ech_cfg])
func ech_ok(c, s):
    c.ech_config_list = ech_list
    s.ech_keys = [{config: ech_cfg, sk: ech_sk}]
let er = connect((c, s) => ech_ok(c, s))
check(er.err == nil and er.got == "ping" and er.c.ech_accepted and er.s.ech_accepted and er.s.server_name == "interop.test", "ECH accepted: " .. to_string(er.err))
func ech_chacha(c, s):
    ech_ok(c, s)
    c.ech_config_list = sslech.make_list([sslech.make_config(7, sslcore.x25519_base(ech_sk), "interop.test", 48, [[1, 3]])])
    s.ech_keys = [{config: sslech.make_config(7, sslcore.x25519_base(ech_sk), "interop.test", 48, [[1, 3]]), sk: ech_sk}]
let erc = connect((c, s) => ech_chacha(c, s))
check(erc.err == nil and erc.got == "ping" and erc.c.ech_accepted, "ECH with ChaCha20-Poly1305 HPKE")
let other_sk = sslcore.random(32)
let other_cfg = sslech.make_config(9, sslcore.x25519_base(other_sk), "interop.test", 48)
func ech_wrong(c, s):
    c.ech_config_list = ech_list
    s.ech_keys = [{config: other_cfg, sk: other_sk}]
let erw = connect((c, s) => ech_wrong(c, s))
check(erw.err != nil and erw.err.find("ECH was rejected", 0) >= 0 and erw.c.ech_retry != nil and sslcore.eq(erw.c.ech_retry, sslech.make_list([other_cfg])), "ECH refused: the retry configs come back")
func ech_none(c, s):
    c.ech_config_list = ech_list
let ern = connect((c, s) => ech_none(c, s))
check(ern.err != nil, "a server without ECH keys makes the ECH client give up")
func ech_hybrid(c, s):
    ech_ok(c, s)
    c.pq = true
let erh = connect((c, s) => ech_hybrid(c, s))
check(erh.err == nil and erh.c.ech_accepted and erh.c.kx_group == 0x11ec, "ECH with the hybrid key share")

func ech_hrr(c, s):
    ech_ok(c, s)
    s.groups = [23]
let ehr = connect((c, s) => ech_hrr(c, s))
check(ehr.err == nil and ehr.got == "ping" and ehr.c.ech_accepted and ehr.s.ech_accepted and ehr.c.kx_group == 23, "ECH across a HelloRetryRequest: " .. to_string(ehr.err) .. to_string(ehr.serr))
func ech_hrr_ref(c, s):
    ech_wrong(c, s)
    s.groups = [23]
let ehf = connect((c, s) => ech_hrr_ref(c, s))
check(ehf.err != nil and ehf.err.find("ECH was rejected", 0) >= 0, "ECH refused after a HelloRetryRequest")
func grease(c, s):
    c.ech_grease = true
let eg = connect((c, s) => grease(c, s))
check(eg.err == nil and eg.got == "ping" and not eg.c.ech_accepted, "GREASE ECH: a server without keys ignores it")
func grease_keys(c, s):
    grease(c, s)
    s.ech_keys = [{config: ech_cfg, sk: ech_sk}]
let eg2 = connect((c, s) => grease_keys(c, s))
check(eg2.err == nil and eg2.got == "ping" and not eg2.s.ech_accepted, "GREASE ECH: a server with keys declines it and the handshake continues")

# 0-RTT (early data)
let store = {}
func early_srv(c, s):
    tickets(c, s)
    s.max_early_data = 16384
    s.early_replay = store
let e1 = connect((c, s) => early_srv(c, s))
check(e1.err == nil and len(e1.c.tickets) > 0 and e1.c.tickets[0].max_early == 16384, "the ticket advertises max_early_data")
let eticket = e1.c.tickets[0]
func early_go(c, s):
    early_srv(c, s)
    c.session = eticket
    c.early_data = sslcore.from_str("early hello")
let e2 = connect((c, s) => early_go(c, s))
check(e2.err == nil and e2.c.resumed and e2.c.early_accepted and e2.s.early_accepted and e2.got == "ping" and sslcore.to_str(e2.s.early_received) == "early hello", "0-RTT data accepted and delivered")
let big = []
for i in range(40000):
    big.append(97 + (i % 20))
func early_big(c, s):
    early_srv(c, s)
    s.max_early_data = 100000
    c.session = eticket
    c.early_data = sslcore.concat([big])
let e2b = connect((c, s) => early_big(c, s))
check(e2b.err == nil and not e2b.c.early_accepted and e2b.got == "ping", "early data larger than the ticket allows is not offered")
func early_norep(c, s):
    tickets(c, s)
    s.max_early_data = 16384
    c.session = eticket
    c.early_data = sslcore.from_str("early hello")
let e3 = connect((c, s) => early_norep(c, s))
check(e3.err == nil and e3.c.resumed and not e3.c.early_accepted and not e3.s.early_accepted and e3.got == "ping", "without an anti-replay store the server refuses early data and skips it")
func early_off(c, s):
    tickets(c, s)
    c.session = eticket
    c.early_data = sslcore.from_str("early hello")
let e4 = connect((c, s) => early_off(c, s))
check(e4.err == nil and e4.c.resumed and not e4.c.early_accepted and e4.got == "ping", "a server that never allowed early data falls back to 1-RTT")
func tickets12(c, s):
    tickets(c, s)
    c.offer = [0xc02b]
let first12 = connect((c, s) => tickets12(c, s))
check(first12.err == nil and len(first12.c.tickets) > 0 and first12.c.v12, "the server issues a ticket (TLS 1.2)")
let saved12 = first12.c.tickets[0]
func resume12(c, s):
    tickets12(c, s)
    c.session = saved12
let second12 = connect((c, s) => resume12(c, s))
check(second12.err == nil and second12.c.resumed and second12.s.resumed and second12.got == "ping", "TLS 1.2 resumption")
func wrongkey(c, s):
    s.ticket_key = sslcore.unhex("ffeeddccbbaa99887766554433221100ffeeddccbbaa99887766554433221100")
    c.session = saved
let third = connect((c, s) => wrongkey(c, s))
check(third.err == nil and not third.c.resumed and third.got == "ping", "a ticket from another key falls back to a full handshake")

# resumption below TLS 1.3: tickets also work for TLS 1.0 / 1.1 (RFC 5077)
for ver in [0x0301, 0x0302, 0x0303]:
    let nm = "TLS 1.0" if ver == 0x0301 else ("TLS 1.1" if ver == 0x0302 else "TLS 1.2 CBC")
    func lg1(c, s):
        legacy(c, s, ver, 0xc009, false)
        s.ticket_key = TKEY
    let lf = connect((c, s) => lg1(c, s))
    check(lf.err == nil and len(lf.c.tickets) > 0 and lf.c.tickets[0].pver == ver, nm .. ": the server issues a ticket")
    let lsaved = lf.c.tickets[0]
    func lg2(c, s):
        lg1(c, s)
        c.session = lsaved
    let ls = connect((c, s) => lg2(c, s))
    check(ls.err == nil and ls.c.resumed and ls.s.resumed and ls.got == "ping", nm .. ": abbreviated handshake with a ticket")
    func lg3(c, s):
        lg1(c, s)
        s.ticket_key = sslcore.unhex("ffeeddccbbaa99887766554433221100ffeeddccbbaa99887766554433221100")
        c.session = lsaved
    let lw = connect((c, s) => lg3(c, s))
    check(lw.err == nil and not lw.c.resumed and lw.got == "ping", nm .. ": a ticket from another key falls back to a full handshake")
# a ticket from TLS 1.0 is not used for a TLS 1.1 connection
func vmix1(c, s):
    legacy(c, s, 0x0301, 0xc009, false)
    s.ticket_key = TKEY
let vf = connect((c, s) => vmix1(c, s))
func vmix2(c, s):
    legacy(c, s, 0x0302, 0xc009, false)
    s.ticket_key = TKEY
    c.session = vf.c.tickets[0]
let vm = connect((c, s) => vmix2(c, s))
check(vm.err == nil and not vm.c.resumed and vm.got == "ping", "a TLS 1.0 ticket does not resume a TLS 1.1 connection")

# client certificates
func auth(c, s, name, mode = "require"):
    s.client_auth = mode
    s.client_roots = client_roots
    if name != nil:
        c.client_chain = ders("client_" .. name .. ".pem")
        c.client_key = sslkey.load(read("client_" .. name .. ".key"))
for name in ["ec256", "ec384", "ed", "rsa"]:
    let r = ok("client certificate " .. name .. " (TLS 1.3)", (c, s) => auth(c, s, name), "TLS 1.3")
    check(r.s.peer_chain != nil and r.s.peer_chain[0].cn == "client " .. name, "the server saw the " .. name .. " certificate")
    ok("client certificate " .. name .. " (TLS 1.2)", (c, s) => auth12(c, s, name), "TLS 1.2")
func auth12(c, s, name):
    auth(c, s, name)
    c.offer = [0xc02b]
# client certificates below TLS 1.2: no signature scheme on the wire (RSA signs MD5 || SHA-1, ECDSA signs SHA-1)
func authl(c, s, name, ver, suite):
    auth(c, s, name)
    legacy(c, s, ver, suite, false)
    s.client_auth = "require"
for ver in [0x0301, 0x0302]:
    let nm = "TLS 1.0" if ver == 0x0301 else "TLS 1.1"
    for name in ["ec256", "ec384", "rsa"]:
        let rl = ok("client certificate " .. name .. " (" .. nm .. ")", (c, s) => authl(c, s, name, ver, 0xc009), nm)
        check(rl.s.peer_chain != nil and rl.s.peer_chain[0].cn == "client " .. name, "the " .. nm .. " server saw the " .. name .. " certificate")
    refused("an Ed25519 client certificate cannot be used in " .. nm, (c, s) => authl(c, s, "ed", ver, 0xc009))
    refused("a required client certificate is missing (" .. nm .. ")", (c, s) => authl(c, s, nil, ver, 0xc009))
refused("a required client certificate is missing", (c, s) => auth(c, s, nil))
let opt = ok("an optional client certificate may be absent", (c, s) => auth(c, s, nil, "request"))
check(opt.s.peer_chain == nil, "no certificate was recorded")
func wrongca(c, s):
    auth(c, s, "ec256")
    s.client_roots = roots
refused("a client certificate from an unknown CA", (c, s) => wrongca(c, s))

# exporter and key log
let e = connect((c, s) => nil)
check(sslcore.eq(e.c.export_keying_material("EXPORTER-test", nil, 32), e.s.export_keying_material("EXPORTER-test", nil, 32)), "exporter agrees (TLS 1.3)")
check(not sslcore.eq(e.c.export_keying_material("EXPORTER-test", nil, 32), e.c.export_keying_material("EXPORTER-other", nil, 32)), "exporter depends on the label")
check(not sslcore.eq(e.c.export_keying_material("EXPORTER-test", sslcore.from_str("ctx"), 32), e.c.export_keying_material("EXPORTER-test", nil, 32)), "exporter depends on the context")
let e12 = connect((c, s) => ex12(c, s))
func ex12(c, s):
    c.offer = [0xc02b]
check(sslcore.eq(e12.c.export_keying_material("EXPORTER-test", sslcore.from_str("ctx"), 20), e12.s.export_keying_material("EXPORTER-test", sslcore.from_str("ctx"), 20)), "exporter agrees (TLS 1.2)")
let lines = []
func logit(c, s):
    c.keylog = (l) => lines.append(l)
connect((c, s) => logit(c, s))
check(len(lines) == 5 and lines[0].find("CLIENT_HANDSHAKE_TRAFFIC_SECRET", 0) == 0, "key log lines (TLS 1.3)")

# SNI picks the certificate
func sni(c, s):
    s.chain = ders("ec.pem")
    s.on_sni = (name) => ([ders("rsa.pem"), sslkey.load(read("rsa.key"))] if name == "interop.test" else nil)
let rs = connect((c, s) => sni(c, s))
check(rs.err == nil and rs.c.peer_chain[0].key_alg == "1.2.840.113549.1.1.1", "on_sni selects the RSA certificate")
print(fails == 0)
