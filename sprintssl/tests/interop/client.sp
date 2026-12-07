# TLS client driven by interop.py over stdin/stdout (lockstep hex lines; Sprint has no sockets here):
#   "W <hex>"  bytes the client sends        "N"  the client wants to read
# the driver answers N with "D <hex>" (bytes), "T" (nothing yet) or "C" (closed).   stdin starts with four lines: root.pem path, host, alpn or "-", cipher suite ids (comma separated) or "-", "resume" / "keyupdate" or "-", client certificate name (ec256 / ec384 / ed) or "-"
import fs
import io
import sslcore
import sprintssl
import ssltls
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
func once(session):
    print("CONN")
    io.flush()
    let c = ssltls.Conn("client", Bridge())
    c.server_name = host
    c.roots = roots
    c.alpn = alpn
    c.session = session
    if suites != nil:
        c.offer = suites
    if cert_name != "-":
        let parts = root_path.split("/")
        let dir = parts.slice(0, len(parts) - 1).join("/") .. "/"
        let ders = []
        for d in x509.pem_certs(sslcore.to_str(fs.read_bytes(dir .. "client_" .. cert_name .. ".pem"))):
            ders.append(d)
        c.client_chain = ders
        let k = sslcore.unhex(io_trim(sslcore.to_str(fs.read_bytes(dir .. "client_" .. cert_name .. ".key.hex"))))
        if cert_name == "ed":
            c.client_key = {kind: "ed25519", seed: k}
        else:
            c.client_key = {kind: "ecdsa", curve: 256 if cert_name == "ec256" else 384, priv: k}
    c.handshake()
    let r = sprintssl.http_get(c, host, "/")
    return [c, r]
try:
    let a = once(nil)
    let c = a[0]
    let r = a[1]
    if mode == "resume":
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
    print("RESULT ok " .. to_string(r.status) .. " " .. to_string(len(r.body)) .. " " .. to_string(c.negotiated_alpn))
catch e:
    print("RESULT error " .. to_string(e))
io.flush()
