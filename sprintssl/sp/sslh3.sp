# HTTP/3 (RFC 9114) over SprintSSL QUIC, event driven like sslquic.Connection: call process() after every receive()/poll().
#
#   let h = sslh3.H3(conn, "client")                      # conn: sslquic.Connection
#   let sid = h.request("GET", "example.com", "/", [["accept", "*/*"]], nil)       # needs conn.established, or conn.session (0-RTT)
#   h.process(); let r = h.response(sid)                  # nil until complete, then {status, headers, header_list, body, trailers}
#   let s = sslh3.H3(conn, "server", (req) => {status: 200, headers: [["content-type", "text/plain"]], body: "hi"})
# QPACK runs with the dynamic table disabled (capacity 0).
import sslcore
import sslquic
import sslqpack

const T_DATA = 0
const T_HEADERS = 1
const T_SETTINGS = 4
const T_GOAWAY = 7
const E_NO_ERROR = 0x100
const E_GENERAL = 0x101
const E_STREAM_CREATION = 0x103
const E_CLOSED_CRITICAL = 0x104
const E_FRAME_UNEXPECTED = 0x105
const E_FRAME_ERROR = 0x106
const E_EXCESSIVE_LOAD = 0x107
const E_ID_ERROR = 0x108
const E_SETTINGS_ERROR = 0x109
const E_MISSING_SETTINGS = 0x10a
const E_MESSAGE_ERROR = 0x10e
const E_QPACK_DECOMPRESSION = 0x200
const E_QPACK_ENCODER = 0x201
const E_QPACK_DECODER = 0x202
const QPACK_CAP = 4096
const QPACK_BLOCKED = 16
const MAX_FRAME = 1048576
const MAX_HEADERS = 65536
const HOP = {connection: true, "keep-alive": true, "proxy-connection": true, "transfer-encoding": true, upgrade: true, host: true}

func cat(parts):
    return sslcore.concat(parts)

func frame(type, payload):
    return cat([sslquic.varint(type), sslquic.varint(len(payload)), payload])

class Req:
    let id = 0
    let buf = nil
    let headers = nil
    let parts = nil
    let trailers = nil
    let body_len = 0
    let done = false
    let answered = false
    let bad = false
    let blocked = false          # its field section waits for QPACK inserts
    let early = false            # some of it arrived in 0-RTT packets (replayable)
    func init(self, id):
        self.id = id
        self.buf = cat([[]])
        self.parts = []

export class H3:
    let conn = nil
    let role = ""
    let handler = nil
    let started = false
    let reqs = nil
    let uni = nil                # peer unidirectional streams: id -> {kind, buf}
    let control_seen = false
    let peer_settings = nil
    let goaway = nil
    let results = nil
    let local_goaway = false
    let served = 0
    let ctrl_id = nil
    let enc_id = nil
    let dec_id = nil
    let finished = nil           # request streams that are complete (late duplicates of their data are ignored)
    let qenc = nil
    let qdec = nil

    func init(self, conn, role, handler = nil):
        self.conn = conn
        self.role = role
        self.handler = handler
        self.reqs = {}
        self.uni = {}
        self.results = {}
        self.finished = {}
        self.qenc = sslqpack.Encoder()
        self.qdec = sslqpack.Decoder(QPACK_CAP, QPACK_BLOCKED)

    let err_code = 0
    func raise(self, code, why):
        self.err_code = code
        throw error("EH3", why)

    func fail(self, code, why):
        self.conn.app_close(code, why)

    func start(self):
        let c = self.conn
        let ctrl = c.stream_open(false)
        let enc = c.stream_open(false)
        let dec = c.stream_open(false)
        if ctrl == nil or enc == nil or dec == nil:
            return nil
        self.ctrl_id = ctrl
        self.enc_id = enc
        self.dec_id = dec
        let st = cat([sslquic.varint(1), sslquic.varint(QPACK_CAP), sslquic.varint(7), sslquic.varint(QPACK_BLOCKED), sslquic.varint(6), sslquic.varint(MAX_HEADERS)])
        c.stream_write(ctrl, cat([[0], frame(T_SETTINGS, st)]), false)
        c.stream_write(enc, [2], false)
        c.stream_write(dec, [3], false)
        self.started = true

    # ---- client ----
    func request(self, method, authority, path, headers = [], body = nil, scheme = "https"):
        if not self.started:
            self.start()
        if not self.started:
            throw error("EH3", "the connection is not ready for requests")
        let list = [[":method", method], [":scheme", scheme], [":authority", authority], [":path", path]]
        let has_ua = false
        let has_cl = false
        for h in headers:
            let n = h[0].lower()
            if HOP[n] != nil:
                continue
            if n == "user-agent":
                has_ua = true
            if n == "content-length":
                has_cl = true
            list.append([n, h[1]])
        if not has_ua:
            list.append(["user-agent", "SprintSSL"])
        let data = nil
        if body != nil:
            data = body if type(body) != "string" else sslcore.from_str(body)
            if not has_cl:
                list.append(["content-length", to_string(len(data))])
        let sid = self.conn.stream_open(true)
        if sid == nil:
            throw error("EH3", "the peer's stream limit is reached")
        let parts = [frame(T_HEADERS, self.encode_headers(list, sid))]
        if data != nil and len(data) > 0:
            parts.append(frame(T_DATA, data))
        self.conn.stream_write(sid, cat(parts), true)
        self.reqs[sid] = Req(sid)
        return sid

    func response(self, sid):
        let r = self.results[sid]
        if r == nil:
            return nil
        self.results[sid] = nil
        return r

    # a field section for `stream`; new dynamic table entries go out on the encoder stream first
    func encode_headers(self, list, stream):
        if self.peer_settings != nil and self.started:
            self.qenc.configure(self.peer_settings[1] ?? 0, self.peer_settings[7] ?? 0)
        let blk = self.qenc.encode(list, stream)
        self.flush_qpack()
        return blk

    func flush_qpack(self):
        let eo = self.qenc.take_out()
        if len(eo) > 0 and self.enc_id != nil:
            self.conn.stream_write(self.enc_id, eo, false)
        let dd = self.qdec.take_out()
        if len(dd) > 0 and self.dec_id != nil:
            self.conn.stream_write(self.dec_id, dd, false)

    # ---- processing ----
    func process(self):
        let c = self.conn
        if (c.established or c.session != nil) and not self.started and not c.closed:
            self.start()      # a client with a ticket starts at once: its requests go out as 0-RTT
        for id in c.take_readable():
            try:
                self.on_stream(id)
            catch e:
                self.fail(self.err_code if self.err_code != 0 else E_GENERAL, to_string(e))
                return nil
        # sections that waited for encoder-stream data
        let nb = 0
        for id in self.reqs:
            let rq = self.reqs[id]
            if rq != nil and rq.blocked:
                nb += 1
                try:
                    self.on_stream(id)
                catch e:
                    self.fail(self.err_code if self.err_code != 0 else E_GENERAL, to_string(e))
                    return nil
        if nb > QPACK_BLOCKED:
            self.fail(E_QPACK_DECOMPRESSION, "too many blocked streams")
        self.flush_qpack()
        if self.role == "server":
            self.serve_ready()

    func on_stream(self, id):
        let c = self.conn
        let data = c.stream_read(id)
        let isuni = (id & 2) != 0
        if isuni:
            let u = self.uni[id]
            if u == nil:
                u = {kind: nil, buf: cat([[]])}
                self.uni[id] = u
            if data != nil:
                u.buf = cat([u.buf, data])
            if u.kind == nil:
                let t = sslquic.read_varint(u.buf, 0)
                if t == nil:
                    return nil
                u.buf = u.buf.slice(t[1])
                u.kind = t[0]
                if u.kind == 0:
                    if self.control_seen:
                        self.raise(E_STREAM_CREATION, "second control stream")
                    self.control_seen = true
                elif u.kind == 1:
                    self.raise(E_ID_ERROR if self.role == "client" else E_STREAM_CREATION, "unexpected push stream")
            self.on_uni(id, u)
            if c.stream_done(id) and (u.kind == 0 or u.kind == 2 or u.kind == 3):
                self.raise(E_CLOSED_CRITICAL, "a critical stream was closed")
            return nil
        if (id & 1) == 1:
            self.raise(E_STREAM_CREATION, "server initiated bidirectional stream")
        let rq = self.reqs[id]
        if rq == nil and self.finished[id] == true:
            return nil
        if rq == nil:
            if self.role == "client":
                self.raise(E_STREAM_CREATION, "data on an unknown stream")
            rq = Req(id)
            self.reqs[id] = rq
        if self.role == "server" and c.streams[id] != nil and c.streams[id].early:
            rq.early = true
        if data != nil:
            rq.buf = cat([rq.buf, data])
        self.on_request_frames(rq)
        if c.stream_done(id) and not rq.done:
            if rq.blocked:
                return nil
            if len(rq.buf) != 0:
                self.raise(E_FRAME_ERROR, "truncated frame at the end of a stream")
            if rq.headers == nil:
                self.raise(E_FRAME_UNEXPECTED, "stream ended without HEADERS")
            rq.done = true
            if self.role == "client":
                self.finish_response(rq)

    func next_frame(self, buf, limit):
        let t = sslquic.read_varint(buf, 0)
        if t == nil:
            return nil
        let l = sslquic.read_varint(buf, t[1])
        if l == nil:
            return nil
        if l[0] > limit:
            self.raise(E_EXCESSIVE_LOAD, "frame too large")
        let hdr = t[1] + l[1]
        if len(buf) < hdr + l[0]:
            return nil
        return [t[0], buf.slice(hdr, hdr + l[0]), hdr + l[0]]

    func on_uni(self, id, u):
        if u.kind == 0:
            while true:
                let f = self.next_frame(u.buf, MAX_FRAME)
                if f == nil:
                    break
                u.buf = u.buf.slice(f[2])
                if self.peer_settings == nil:
                    if f[0] != T_SETTINGS:
                        self.raise(E_MISSING_SETTINGS, "the control stream must start with SETTINGS")
                    self.peer_settings = self.parse_settings(f[1])
                elif f[0] == T_SETTINGS or f[0] == T_DATA or f[0] == T_HEADERS:
                    self.raise(E_FRAME_UNEXPECTED, "frame not allowed on the control stream")
                elif f[0] == T_GOAWAY:
                    let v = sslquic.read_varint(f[1], 0)
                    if v == nil:
                        self.raise(E_FRAME_ERROR, "bad GOAWAY")
                    self.goaway = v[0]
        elif u.kind == 2:
            let n = 0
            try:
                n = self.qdec.encoder_data(u.buf)
            catch e:
                self.raise(E_QPACK_ENCODER, to_string(e))
            u.buf = u.buf.slice(n)
        elif u.kind == 3:
            let n = 0
            try:
                n = self.qenc.decoder_data(u.buf)
            catch e:
                self.raise(E_QPACK_DECODER, to_string(e))
            u.buf = u.buf.slice(n)
        else:
            u.buf = cat([[]])                                      # unknown types: ignored

    func parse_settings(self, b):
        let o = 0
        let out = {}
        while o < len(b):
            let k = sslquic.read_varint(b, o)
            if k == nil:
                self.raise(E_FRAME_ERROR, "bad SETTINGS")
            o += k[1]
            let v = sslquic.read_varint(b, o)
            if v == nil:
                self.raise(E_FRAME_ERROR, "bad SETTINGS")
            o += v[1]
            if k[0] == 0 or k[0] == 2 or k[0] == 3 or k[0] == 4 or k[0] == 5:
                self.raise(E_SETTINGS_ERROR, "an HTTP/2 setting in SETTINGS")
            if out[k[0]] != nil:
                self.raise(E_SETTINGS_ERROR, "duplicate setting")
            out[k[0]] = v[0]
        return out

    func on_request_frames(self, rq):
        rq.blocked = false
        while true:
            let f = self.next_frame(rq.buf, MAX_FRAME)
            if f == nil:
                break
            let t = f[0]
            let list = nil
            if t == T_HEADERS:
                if len(f[1]) > MAX_HEADERS:
                    self.raise(E_EXCESSIVE_LOAD, "field section too large")
                try:
                    list = self.qdec.decode_section(f[1], rq.id, MAX_HEADERS)
                catch e:
                    self.raise(E_QPACK_DECOMPRESSION, to_string(e))
                if list == nil:
                    rq.blocked = true                              # waits for inserts; the frame stays in the buffer
                    break
            rq.buf = rq.buf.slice(f[2])
            if t == T_HEADERS:
                if rq.headers == nil:
                    if self.role == "client" and len(list) > 0 and list[0][0] == ":status" and list[0][1].starts_with("1"):
                        continue                                    # informational response
                    rq.headers = list
                elif rq.trailers == nil and len(rq.parts) >= 0:
                    rq.trailers = list
                else:
                    self.raise(E_FRAME_UNEXPECTED, "HEADERS after trailers")
            elif t == T_DATA:
                if rq.headers == nil or rq.trailers != nil:
                    self.raise(E_FRAME_UNEXPECTED, "DATA out of order")
                rq.parts.append(f[1])
                rq.body_len += len(f[1])
                if rq.body_len > 268435456:
                    self.raise(E_EXCESSIVE_LOAD, "body too large")
            elif t == T_SETTINGS or t == T_GOAWAY or t == 3 or t == 13:
                self.raise(E_FRAME_UNEXPECTED, "frame not allowed on a request stream")
            # unknown frame types are ignored

    func finish_response(self, rq):
        let status = 0
        let hd = {}
        for h in rq.headers:
            if h[0] == ":status":
                status = to_int(h[1])
            elif hd[h[0]] == nil:
                hd[h[0]] = h[1]
            else:
                hd[h[0]] = hd[h[0]] .. (("; " if h[0] == "cookie" else ", ") .. h[1])
        self.results[rq.id] = {status: status, headers: hd, header_list: rq.headers, body: cat(rq.parts), trailers: rq.trailers}
        self.reqs[rq.id] = nil
        self.finished[rq.id] = true

    # ---- server ----
    func serve_ready(self):
        for id in self.reqs:
            let rq = self.reqs[id]
            if rq != nil and rq.done and not rq.answered:
                rq.answered = true
                self.respond(rq)
                self.served += 1
        # forget answered requests
        let dead = []
        for id in self.reqs:
            if self.reqs[id].answered:
                dead.append(id)
        for id in dead:
            self.reqs[id] = nil
            self.finished[id] = true

    func respond(self, rq):
        let method = nil
        let path = nil
        let authority = nil
        let scheme = nil
        let hd = {}
        let ok = true
        let seen_regular = false
        for h in rq.headers:
            let n = h[0]
            if n != n.lower():
                ok = false
            if n.starts_with(":"):
                if seen_regular:
                    ok = false
                if n == ":method":
                    method = h[1]
                elif n == ":path":
                    path = h[1]
                elif n == ":authority":
                    authority = h[1]
                elif n == ":scheme":
                    scheme = h[1]
                else:
                    ok = false
            else:
                seen_regular = true
                if HOP[n] != nil and n != "host":
                    ok = false
                if hd[n] == nil:
                    hd[n] = h[1]
                else:
                    hd[n] = hd[n] .. (("; " if n == "cookie" else ", ") .. h[1])
        if method == nil or (method != "CONNECT" and (path == nil or scheme == nil)):
            ok = false
        let res = nil
        if ok and rq.early and method != "GET" and method != "HEAD" and method != "OPTIONS":
            res = {status: 425, headers: [["content-type", "text/plain"]], body: "too early"}      # RFC 8470: early data may be replayed
        elif not ok:
            res = {status: 400, headers: [["content-type", "text/plain"]], body: "malformed request"}
        else:
            try:
                res = self.handler({method: method, path: path, authority: authority, scheme: scheme, headers: hd, header_list: rq.headers, body: cat(rq.parts), trailers: rq.trailers, stream: rq.id, early: rq.early})
            catch e:
                res = {status: 500, headers: [["content-type", "text/plain"]], body: "internal error"}
        let list = [[":status", to_string(res.status)]]
        let has_cl = false
        for h in res.headers ?? []:
            let n = h[0].lower()
            if HOP[n] != nil:
                continue
            if n == "content-length":
                has_cl = true
            list.append([n, h[1]])
        let body = res.body
        if body == nil:
            body = cat([[]])
        elif type(body) == "string":
            body = sslcore.from_str(body)
        if not has_cl:
            list.append(["content-length", to_string(len(body))])
        let parts = [frame(T_HEADERS, self.encode_headers(list, rq.id))]
        let o = 0
        while o < len(body):
            let n = 16384 if len(body) - o > 16384 else len(body) - o
            parts.append(frame(T_DATA, body.slice(o, o + n)))
            o += n
        self.conn.stream_write(rq.id, cat(parts), true)
