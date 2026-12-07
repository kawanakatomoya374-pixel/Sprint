# TLS client driven by interop.py over stdin/stdout (lockstep hex lines; Sprint has no sockets here):
#   "W <hex>"  bytes the client sends        "N"  the client wants to read
# the driver answers N with "D <hex>" (bytes), "T" (nothing yet) or "C" (closed).   stdin starts with four lines: root.pem path, host, alpn or "-", cipher suite ids (comma separated) or "-"
import fs
import io
import sslcore
import sprintssl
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
try:
    let c = sprintssl.connect(Bridge(), host, roots, nil, alpn, suites)
    let r = sprintssl.http_get(c, host, "/")
    print("RESULT ok " .. to_string(r.status) .. " " .. to_string(len(r.body)) .. " " .. to_string(c.negotiated_alpn))
catch e:
    print("RESULT error " .. to_string(e))
io.flush()
