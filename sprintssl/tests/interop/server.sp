# TLS server driven by interop_server.py over stdin/stdout (the same lockstep hex lines as client.sp: "W <hex>" bytes the server sends, "N" the server wants to read,
# answered with "D <hex>", "T" or "C"). stdin: chain pem path, key pem path, alpn ("-" or comma list), versions ("13,12" ...), suites ("-" or ids), groups ("-" or ids),
# client auth ("none" | "request" | "require"), client roots pem path or "-", ticket key hex or "-", now (unix seconds) or "-"
import fs
import io
import sslcore
import sprintssl
import sslh2
import ssltls
import sslkey
import sslx509 as x509
import typed

class Bridge:
    func send(self, b):
        print("W " .. sslcore.hex(b))
        io.flush()
    func recv(self, max, ms):
        print("N")
        io.flush()
        let l = io.read_line()
        if l == nil or l.trim() == "C":
            return typed.u8([])
        if l.trim() == "T":
            return nil
        return sslcore.unhex(l.trim().slice(2))

func ints(s):
    let out = []
    for t in s.split(","):
        out.append(to_int(t))
    return out

let chain_path = io.read_line().trim()
let key_path = io.read_line().trim()
let alpn_s = io.read_line().trim()
let versions_s = io.read_line().trim()
let suites_s = io.read_line().trim()
let groups_s = io.read_line().trim()
let auth = io.read_line().trim()
let croots = io.read_line().trim()
let tkey = io.read_line().trim()
let now_s = io.read_line().trim()
let c = ssltls.Conn("server", Bridge())
let chain = []
for d in x509.pem_certs(sslcore.to_str(fs.read_bytes(chain_path))):
    chain.append(d)
c.chain = chain
c.server_key = sslkey.load(sslcore.to_str(fs.read_bytes(key_path)))
if alpn_s != "-":
    c.alpn = alpn_s.split(",")
let vs = []
for v in versions_s.split(","):
    vs.append({"13": 0x0304, "12": 0x0303, "11": 0x0302, "10": 0x0301}[v])
c.versions = vs
if suites_s != "-":
    c.server_suites = ints(suites_s)
if groups_s != "-":
    c.groups = ints(groups_s)
if auth.ends_with("+cc"):
    c.cert_compress = true
    auth = auth.slice(0, len(auth) - 3)
elif auth.contains("+cc="):         # +cc=2 : send brotli (1 zlib, 2 brotli, 3 zstd) when the client offers it
    let ci = auth.find("+cc=", 0)
    c.cert_compress = true
    c.cert_send_algs = ints(auth.slice(ci + 4, ci + 5))
    auth = auth.slice(0, ci)
let ech_i = auth.find("+ech=", 0)
if ech_i >= 0:
    let spec = auth.slice(ech_i + 5, len(auth)).split("|")
    c.ech_keys = [{config: fs.read_bytes(spec[0]), sk: fs.read_bytes(spec[1])}]
    auth = auth.slice(0, ech_i)
if auth.ends_with("+early"):
    c.max_early_data = 16384
    c.early_replay = {}
    auth = auth.slice(0, len(auth) - 6)
c.client_auth = auth
if croots != "-":
    c.client_roots = sprintssl.load_roots(sslcore.to_str(fs.read_bytes(croots)))
if tkey != "-":
    c.ticket_key = sslcore.unhex(tkey)
if now_s != "-":
    c.now = to_int(now_s)
func h2_handler(req, c):
    if req.path == "/echo":
        return {status: 200, headers: [["content-type", "application/octet-stream"]], body: req.body}
    if req.path == "/big":
        let b = []
        for i in range(300000):
            b.append(i & 255)
        return {status: 200, headers: [], body: sslcore.concat([b])}
    return {status: 200, headers: [["content-type", "text/plain"]], body: "hello from sprint h2 " .. req.method .. " " .. req.path}

try:
    c.handshake()
    if c.negotiated_alpn == "h2":
        let n = sslh2.Server(c, (req) => h2_handler(req, c)).serve(5000)
        print("RESULT ok h2 " .. to_string(n) .. " alpn=h2 exp=" .. sslcore.hex(c.export_keying_material("EXPORTER-sprintssl-test", nil, 16)))
        io.flush()
    else:
        let req = c.read(4096, 5000)
        let who = "-"
        if c.peer_chain != nil and len(c.peer_chain) > 0:
            who = c.peer_chain[0].cn ?? "?"
        let body = sslcore.from_str("hello from sprint " .. to_string(c.negotiated_alpn) .. " sni=" .. to_string(c.server_name) .. " client=" .. who .. " early=" .. (sslcore.to_str(c.early_received) if c.early_received != nil else "-") .. " ech=" .. to_string(c.ech_accepted))
        c.write(sslcore.concat([sslcore.from_str("HTTP/1.0 200 OK\r\nContent-Length: " .. to_string(len(body)) .. "\r\n\r\n"), body]))
        print("RESULT ok " .. ("12" if c.v12 else "13") .. " " .. to_string(c.suite.name) .. " resumed=" .. to_string(c.resumed) .. " alpn=" .. to_string(c.negotiated_alpn) .. " client=" .. who .. " cert-alg=" .. to_string(c.cert_alg_used) .. " exp=" .. sslcore.hex(c.export_keying_material("EXPORTER-sprintssl-test", nil, 16)))
        c.close()
catch e:
    print("RESULT error " .. to_string(e))
io.flush()
