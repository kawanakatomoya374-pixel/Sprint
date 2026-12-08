# TLS client driven by interop.py over stdin/stdout (lockstep hex lines; Sprint has no sockets here):
#   "W <hex>"  bytes the client sends        "N"  the client wants to read
# the driver answers N with "D <hex>" (bytes), "T" (nothing yet) or "C" (closed).   stdin starts with four lines: root.pem path, host, alpn or "-", cipher suite ids (comma separated) or "-", "resume" / "keyupdate" or "-", client certificate name (ec256 / ec384 / ed) or "-"
import fs
import io
import sslcore
import sprintssl
import sslh2
import ssltls
import sslkey
import sslx509 as x509
import typed

func io_trim(s):
    return s.trim()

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

let root_path = io.read_line().trim()
let host = io.read_line().trim()
let alpn_name = io.read_line().trim()
let suite_ids = io.read_line().trim()
let suites = nil
if suite_ids != "-":
    suites = []
    for t in suite_ids.split(","):
        suites.append(to_int(t))
let roots = sprintssl.load_roots(sslcore.to_str(fs.read_bytes(root_path)))
let alpn = [alpn_name] if alpn_name != "-" else nil
let mode = io.read_line().trim()
let cert_name = io.read_line().trim()
# HTTP/2: a GET, an echoed 50 KB POST, a 300 KB download and three concurrent requests; the result is shaped like http_get's
func h2_run(c):
    let h = sslh2.Client(c)
    let r = h.request("GET", host, "/hello")
    if r.status != 200 or sslcore.to_str(r.body).find("hello", 0) < 0:
        throw error("EH2", "bad GET: " .. to_string(r.status) .. " " .. sslcore.to_str(r.body))
    let up = []
    for i in range(50000):
        up.append((i * 3) & 255)
    let upb = sslcore.concat([up])
    let e = h.request("POST", host, "/echo", [["content-type", "application/octet-stream"]], upb)
    if e.status != 200 or not sslcore.eq(e.body, upb):
        throw error("EH2", "the echo differs")
    let big = h.request("GET", host, "/big")
    if len(big.body) != 300000 or big.body[299999] != (299999 & 255):
        throw error("EH2", "bad download of " .. to_string(len(big.body)))
    let ids = [h.submit("GET", host, "/a"), h.submit("GET", host, "/b"), h.submit("POST", host, "/echo", [], "xyz")]
    for i in range(3):
        let x = h.wait(ids[2 - i])
        if x.status != 200:
            throw error("EH2", "concurrent request failed")
    h.close()
    return {status: 200, headers: {}, body: sslcore.from_str("h2 ok")}

func once(session, early = nil):
    print("CONN")
    io.flush()
    let c = ssltls.Conn("client", Bridge())
    c.server_name = host
    c.roots = roots
    c.pq = true
    c.cert_compress = mode.starts_with("certcomp")
    if mode == "certcomp:brotli":
        c.cert_algs = [2]
    elif mode == "certcomp:zstd":
        c.cert_algs = [3]
    elif mode == "certcomp:zlib":
        c.cert_algs = [1]
    if mode == "legacy" or mode == "legacy-resume":
        c.min_version = 0x0301
    if mode.starts_with("ech="):
        c.ech_config_list = fs.read_bytes(mode.slice(4))
    c.alpn = alpn
    c.session = session
    if early != nil:
        c.early_data = sslcore.from_str(early)
    if suites != nil:
        c.offer = suites
    if cert_name != "-":
        let parts = root_path.split("/")
        let dir = parts.slice(0, len(parts) - 1).join("/") .. "/"
        let ders = []
        for d in x509.pem_certs(sslcore.to_str(fs.read_bytes(dir .. "client_" .. cert_name .. ".pem"))):
            ders.append(d)
        c.client_chain = ders
        c.client_key = sslkey.load(sslcore.to_str(fs.read_bytes(dir .. "client_" .. cert_name .. ".key")))
    c.handshake()
    if mode == "h2":
        return [c, h2_run(c)]
    let r = sprintssl.http_get(c, host, "/")
    return [c, r]
try:
    let a = once(nil)
    let c = a[0]
    let r = a[1]
    if mode == "early":
        if len(c.tickets) == 0:
            throw error("ETLS", "the server sent no ticket")
        let b = once(c.tickets[len(c.tickets) - 1], "early-data-test")
        c = b[0]
        r = b[1]
        if not c.resumed:
            throw error("ETLS", "the second connection was not resumed")
    if mode == "resume" or mode == "legacy-resume":
        if len(c.tickets) == 0:
            throw error("ETLS", "the server sent no ticket")
        let b = once(c.tickets[len(c.tickets) - 1])
        c = b[0]
        r = b[1]
        if not c.resumed:
            throw error("ETLS", "the second connection was not resumed")
    if mode == "keyupdate":
        c.key_update()
        r = sprintssl.http_get(c, host, "/")
    print("RESULT ok " .. to_string(r.status) .. " " .. to_string(len(r.body)) .. " " .. to_string(c.negotiated_alpn) .. (" compressed-cert" if c.cert_was_compressed else "") .. (" cert-alg=" .. to_string(c.cert_alg_used) if c.cert_was_compressed else "") .. (" early-accepted" if c.early_accepted else "") .. (" ech-accepted" if c.ech_accepted else "") .. " ver=" .. c.version_name())
catch e:
    print("RESULT error " .. to_string(e))
io.flush()
