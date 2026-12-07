# sslh2: HTTP/2 (RFC 9113) over a SprintSSL connection, client and server.
#
#   # client (the TLS connection must have negotiated "h2": set conn.alpn = ["h2", "http/1.1"] before the handshake)
#   let h = sslh2.Client(conn)
#   let r = h.request("GET", "example.com", "/", [["accept", "*/*"]])           # {status, headers (dict), header_list, body, trailers}
#   let a = h.submit("POST", "example.com", "/up", [], body)                    # several requests at once ...
#   let b = h.submit("GET", "example.com", "/", [])
#   let rb = h.wait(b); let ra = h.wait(a)                                      # ... collected in any order
#   h.close()
#
#   # server: handler(req) -> {status, headers (array of [name, value]), body}; req = {method, path, authority, scheme, headers (dict), header_list, body}
#   sslh2.Server(conn, handler).serve()
#
# Implemented: SETTINGS, HEADERS / CONTINUATION, DATA with padding, flow control in both directions, PING, RST_STREAM, GOAWAY, WINDOW_UPDATE, trailers, HPACK (sslhpack).
# Not implemented: server push (refused), stream priorities (read and ignored), CONNECT / extended CONNECT. Hostile peers are bounded: concurrent streams, header list size, body size,
# control-frame floods and rapid stream resets end the connection with ENHANCE_YOUR_CALM.
import sslcore
import sslhpack

const PREFACE = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"
const T_DATA = 0
const T_HEADERS = 1
const T_PRIORITY = 2
const T_RST = 3
const T_SETTINGS = 4
const T_PUSH = 5
const T_PING = 6
const T_GOAWAY = 7
const T_WINDOW = 8
const T_CONT = 9
const F_END_STREAM = 1
const F_ACK = 1
const F_END_HEADERS = 4
const F_PADDED = 8
const F_PRIORITY = 32
const E_NONE = 0
const E_PROTOCOL = 1
const E_INTERNAL = 2
const E_FLOW = 3
const E_STREAM_CLOSED = 5
const E_FRAME_SIZE = 6
const E_REFUSED = 7
const E_CANCEL = 8
const E_COMPRESSION = 9
const E_CALM = 11
const INIT_WINDOW = 1048576
const MAX_WINDOW = 2147483647
const CONN_HEADERS = {connection: true, "keep-alive": true, "proxy-connection": true, "transfer-encoding": true, upgrade: true}

func fail(msg):
    throw error("EH2", msg)

func u32(v):
    return [(v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255]

func setting(id, v):
    return [0, id, (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255]

func rd32(b, o):
    return (b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]

func frame(type, flags, sid, payload):
    let n = len(payload)
    return sslcore.concat([[(n >> 16) & 255, (n >> 8) & 255, n & 255, type, flags], u32(sid), payload])

class Stream:
    let id = 0
    let headers = nil            # the first (final) header block: array of [name, value]
    let trailers = nil
    let parts = nil
    let body_len = 0
    let remote_end = false
    let local_end = false
    let send_win = 65535
    let recv_win = INIT_WINDOW
    let reset = nil              # the RST_STREAM error code, when one arrived
    let answered = false         # server: the response has been sent
    func init(self, id, send_win):
        self.id = id
        self.send_win = send_win
        self.parts = []

class Conn:
    let tls = nil
    let role = ""
    let rbuf = nil
    let dec = nil
    let streams = nil
    let live = nil
    let next_id = 1
    let last_peer = 0
    let send_win = 65535
    let recv_win = 65535 + INIT_WINDOW - 65535
    let peer_initial = 65535
    let peer_max_frame = 16384
    let peer_max_streams = 100
    let max_streams = 100
    let max_body = 67108864
    let max_list = 65536
    let hb = nil                 # a header block being assembled: [sid, end_stream, parts]
    let goaway = nil             # [last stream id, error code] from the peer
    let closing = false
    let ctrl = 0
    let resets = 0
    let ready = nil              # server: streams whose request is complete
    let timeout = 15000
    let got_settings = false

    func init(self, tls, role):
        self.tls = tls
        self.role = role
        self.rbuf = sslcore.concat([[]])
        self.dec = sslhpack.Decoder(4096, self.max_list)
        self.streams = {}
        self.live = []
        self.ready = []
        self.next_id = 1 if role == "client" else 2
        self.recv_win = 65535

    func send(self, b):
        self.tls.write(b)

    func goaway_send(self, code, msg):
        try:
            self.send(frame(T_GOAWAY, 0, 0, sslcore.concat([u32(self.last_peer), u32(code), sslcore.from_str(msg)])))
        catch e:
            pass

    func conn_error(self, code, msg):
        self.closing = true
        self.goaway_send(code, msg)
        fail(msg)

    func stream_error(self, sid, code):
        try:
            self.send(frame(T_RST, 0, sid, u32(code)))
        catch e:
            pass
        let st = self.streams[sid]
        if st != nil:
            st.reset = code
            st.local_end = true

    func start(self):
        let s = []
        s.extend(setting(3, self.max_streams))
        s.extend(setting(4, INIT_WINDOW))
        s.extend(setting(6, self.max_list))
        if self.role == "client":
            s.extend(setting(2, 0))                                     # no server push
        let out = [frame(T_SETTINGS, 0, 0, sslcore.concat([s])), frame(T_WINDOW, 0, 0, u32(INIT_WINDOW - 65535))]
        self.recv_win = INIT_WINDOW
        if self.role == "client":
            out.insert(0, sslcore.from_str(PREFACE))
        self.send(sslcore.concat(out))

    # make sure rbuf holds n bytes; false on timeout
    func fill(self, n, ms):
        while len(self.rbuf) < n:
            let p = self.tls.read(65536, ms)
            if p == nil:
                return false
            if len(p) == 0:
                self.closing = true
                fail("the connection was closed")
            self.rbuf = sslcore.concat([self.rbuf, p])
        return true

    func read_frame(self, ms):
        if not self.fill(9, ms):
            return nil
        let b = self.rbuf
        let n = (b[0] << 16) | (b[1] << 8) | b[2]
        if n > 16384:
            self.conn_error(E_FRAME_SIZE, "a frame larger than SETTINGS_MAX_FRAME_SIZE")
        if not self.fill(9 + n, self.timeout):
            fail("timeout inside a frame")
        b = self.rbuf
        let f = [b[3], b[4], rd32(b, 5) & 0x7fffffff, b.slice(9, 9 + n)]
        self.rbuf = b.slice(9 + n)
        return f

    # read and handle one frame; false when nothing arrived within ms
    func pump(self, ms):
        let f = self.read_frame(ms)
        if f == nil:
            return false
        self.process(f)
        return true

    func abuse(self, n):
        self.ctrl += n
        if self.ctrl > 10000:
            self.conn_error(E_CALM, "too many control frames")

    func apply_settings(self, p):
        if len(p) % 6 != 0:
            self.conn_error(E_FRAME_SIZE, "a SETTINGS frame of the wrong size")
        for i in range(0, len(p), 6):
            let id = (p[i] << 8) | p[i + 1]
            let v = rd32(p, i + 2)
            if id == 2:
                if v > 1:
                    self.conn_error(E_PROTOCOL, "bad SETTINGS_ENABLE_PUSH")
            elif id == 3:
                self.peer_max_streams = v
            elif id == 4:
                if v > MAX_WINDOW:
                    self.conn_error(E_FLOW, "SETTINGS_INITIAL_WINDOW_SIZE too large")
                let delta = v - self.peer_initial
                self.peer_initial = v
                for sid in self.live:
                    let st = self.streams[sid]
                    st.send_win += delta
                    if st.send_win > MAX_WINDOW:
                        self.conn_error(E_FLOW, "a stream window overflowed")
            elif id == 5:
                if v < 16384 or v > 16777215:
                    self.conn_error(E_PROTOCOL, "bad SETTINGS_MAX_FRAME_SIZE")
                self.peer_max_frame = v
        self.send(frame(T_SETTINGS, F_ACK, 0, []))

    func open_count(self):
        let n = 0
        for sid in self.live:
            let st = self.streams[sid]
            if st.reset == nil and not (st.remote_end and st.local_end):
                n += 1
        return n

    func drop(self, sid):
        let keep = []
        for x in self.live:
            if x != sid:
                keep.append(x)
        self.live = keep
        self.streams[sid] = nil

    func is_idle(self, sid):
        if self.role == "client":
            return (sid % 2 == 1 and sid >= self.next_id) or (sid % 2 == 0 and sid > self.last_peer)
        return (sid % 2 == 1 and sid > self.last_peer) or (sid % 2 == 0 and sid >= self.next_id)

    func process(self, f):
        let type = f[0]
        let flags = f[1]
        let sid = f[2]
        let p = f[3]
        if self.hb != nil and (type != T_CONT or sid != self.hb[0]):
            self.conn_error(E_PROTOCOL, "a frame in the middle of a header block")
        if type == T_DATA:
            self.on_data(sid, flags, p)
        elif type == T_HEADERS:
            if sid == 0:
                self.conn_error(E_PROTOCOL, "HEADERS on stream 0")
            let o = 0
            let end = len(p)
            if (flags & F_PADDED) != 0:
                if len(p) < 1 or p[0] >= len(p):
                    self.conn_error(E_PROTOCOL, "bad padding")
                end = len(p) - p[0]
                o = 1
            if (flags & F_PRIORITY) != 0:
                o += 5
            if o > end:
                self.conn_error(E_FRAME_SIZE, "a truncated HEADERS frame")
            self.hb = [sid, (flags & F_END_STREAM) != 0, [p.slice(o, end)], len(p)]
            if (flags & F_END_HEADERS) != 0:
                self.finish_block()
        elif type == T_CONT:
            if self.hb == nil or sid != self.hb[0]:
                self.conn_error(E_PROTOCOL, "an unexpected CONTINUATION")
            self.hb[2].append(p)
            self.hb[3] += len(p)
            if self.hb[3] > self.max_list * 2:
                self.conn_error(E_CALM, "a header block that is too large")
            if (flags & F_END_HEADERS) != 0:
                self.finish_block()
        elif type == T_SETTINGS:
            if sid != 0:
                self.conn_error(E_PROTOCOL, "SETTINGS on a stream")
            self.abuse(1)
            if (flags & F_ACK) != 0:
                if len(p) != 0:
                    self.conn_error(E_FRAME_SIZE, "a SETTINGS ack with a body")
            else:
                self.apply_settings(p)
                self.got_settings = true
        elif type == T_PING:
            if sid != 0 or len(p) != 8:
                self.conn_error(E_PROTOCOL if sid != 0 else E_FRAME_SIZE, "bad PING")
            self.abuse(1)
            if (flags & F_ACK) == 0:
                self.send(frame(T_PING, F_ACK, 0, p))
        elif type == T_WINDOW:
            if len(p) != 4:
                self.conn_error(E_FRAME_SIZE, "bad WINDOW_UPDATE")
            let inc = rd32(p, 0) & 0x7fffffff
            if sid == 0:
                if inc == 0:
                    self.conn_error(E_PROTOCOL, "a zero window increment")
                self.send_win += inc
                if self.send_win > MAX_WINDOW:
                    self.conn_error(E_FLOW, "the connection window overflowed")
            else:
                let st = self.streams[sid]
                if st == nil:
                    if self.is_idle(sid):
                        self.conn_error(E_PROTOCOL, "WINDOW_UPDATE on an idle stream")
                elif inc == 0:
                    self.stream_error(sid, E_PROTOCOL)
                else:
                    st.send_win += inc
                    if st.send_win > MAX_WINDOW:
                        self.stream_error(sid, E_FLOW)
        elif type == T_RST:
            if len(p) != 4 or sid == 0:
                self.conn_error(E_PROTOCOL if sid == 0 else E_FRAME_SIZE, "bad RST_STREAM")
            self.abuse(1)
            self.resets += 1
            if self.resets > 2000:
                self.conn_error(E_CALM, "too many stream resets")
            let st = self.streams[sid]
            if st == nil:
                if self.is_idle(sid):
                    self.conn_error(E_PROTOCOL, "RST_STREAM on an idle stream")
            else:
                st.reset = rd32(p, 0)
        elif type == T_PRIORITY:
            if len(p) != 5 or sid == 0:
                self.conn_error(E_PROTOCOL if sid == 0 else E_FRAME_SIZE, "bad PRIORITY")
            self.abuse(1)
        elif type == T_GOAWAY:
            if sid != 0 or len(p) < 8:
                self.conn_error(E_PROTOCOL, "bad GOAWAY")
            self.goaway = [rd32(p, 0) & 0x7fffffff, rd32(p, 4)]
            self.closing = true
        elif type == T_PUSH:
            self.conn_error(E_PROTOCOL, "PUSH_PROMISE although push is disabled")
        # unknown frame types are ignored (RFC 9113 4.1)

    func replenish(self, st):
        let out = []
        if self.recv_win < INIT_WINDOW // 2:
            out.append(frame(T_WINDOW, 0, 0, u32(INIT_WINDOW - self.recv_win)))
            self.recv_win = INIT_WINDOW
        if st != nil and not st.remote_end and st.recv_win < INIT_WINDOW // 2:
            out.append(frame(T_WINDOW, 0, st.id, u32(INIT_WINDOW - st.recv_win)))
            st.recv_win = INIT_WINDOW
        if len(out) > 0:
            self.send(sslcore.concat(out))

    func on_data(self, sid, flags, p):
        if sid == 0:
            self.conn_error(E_PROTOCOL, "DATA on stream 0")
        let n = len(p)
        self.recv_win -= n
        if self.recv_win < 0:
            self.conn_error(E_FLOW, "the connection window was exceeded")
        let o = 0
        let end = n
        if (flags & F_PADDED) != 0:
            if n < 1 or p[0] >= n:
                self.conn_error(E_PROTOCOL, "bad padding")
            end = n - p[0]
            o = 1
        let st = self.streams[sid]
        if st == nil:
            if self.is_idle(sid):
                self.conn_error(E_PROTOCOL, "DATA on an idle stream")
            self.stream_error(sid, E_STREAM_CLOSED)
            self.replenish(nil)
            return nil
        st.recv_win -= n
        if st.recv_win < 0:
            self.stream_error(sid, E_FLOW)
            return nil
        if st.remote_end:
            self.stream_error(sid, E_STREAM_CLOSED)
            return nil
        if st.headers == nil:
            self.conn_error(E_PROTOCOL, "DATA before HEADERS")
        if st.reset == nil:
            st.body_len += end - o
            if st.body_len > self.max_body:
                self.stream_error(sid, E_CALM)
                return nil
            if end > o:
                st.parts.append(p.slice(o, end))
        if (flags & F_END_STREAM) != 0:
            self.end_remote(st)
        self.replenish(st)

    func end_remote(self, st):
        st.remote_end = true
        if self.role == "server" and st.reset == nil:
            self.ready.append(st.id)

    func finish_block(self):
        let hb = self.hb
        self.hb = nil
        let sid = hb[0]
        let list = nil
        try:
            list = self.dec.decode(sslcore.concat(hb[2]))
        catch e:
            self.conn_error(E_COMPRESSION, "bad header block: " .. to_string(e))
        let st = self.streams[sid]
        if st == nil:
            if self.role == "client" or sid % 2 == 0 or sid <= self.last_peer:
                if self.role == "client" and not self.is_idle(sid):
                    return nil                                               # a late block for a stream we already closed: decoded for the table, then dropped
                self.conn_error(E_PROTOCOL, "HEADERS on a stream that cannot be opened")
            self.last_peer = sid
            if self.open_count() >= self.max_streams:
                try:
                    self.send(frame(T_RST, 0, sid, u32(E_REFUSED)))
                catch e:
                    pass
                return nil
            st = Stream(sid, self.peer_initial)
            self.streams[sid] = st
            self.live.append(sid)
            self.check_headers(st, list, true)
            st.headers = list
            if hb[1]:
                self.end_remote(st)
            return nil
        if self.role == "client" and st.headers != nil and st.trailers == nil and not st.remote_end:
            pass
        if st.headers == nil:
            if self.role == "client":
                let status = nil
                for h in list:
                    if h[0] == ":status":
                        status = h[1]
                if status == nil or len(status) != 3:
                    self.stream_error(sid, E_PROTOCOL)
                    return nil
                if status.slice(0, 1) == "1" and status != "101":
                    return nil                                               # informational: wait for the final response
                self.check_headers(st, list, false)
            st.headers = list
            if hb[1]:
                self.end_remote(st)
            return nil
        # trailers
        if not hb[1]:
            self.stream_error(sid, E_PROTOCOL)
            return nil
        for h in list:
            if h[0].slice(0, 1) == ":":
                self.stream_error(sid, E_PROTOCOL)
                return nil
        st.trailers = list
        self.end_remote(st)

    # RFC 9113 8.2 / 8.3: lower-case names, pseudo-headers first and complete, no connection-specific headers
    func check_headers(self, st, list, request):
        let seen = {}
        let regular = false
        for h in list:
            let n = h[0]
            if n != n.lower() or len(n) == 0:
                return self.stream_error(st.id, E_PROTOCOL)
            if n.slice(0, 1) == ":":
                if regular or seen[n] != nil:
                    return self.stream_error(st.id, E_PROTOCOL)
                seen[n] = true
            else:
                regular = true
                if CONN_HEADERS[n] != nil or (n == "te" and h[1] != "trailers"):
                    return self.stream_error(st.id, E_PROTOCOL)
        if request:
            if seen[":method"] == nil or seen[":scheme"] == nil or seen[":path"] == nil or seen[":status"] != nil:
                return self.stream_error(st.id, E_PROTOCOL)
        elif seen[":status"] == nil or seen[":method"] != nil:
            return self.stream_error(st.id, E_PROTOCOL)

    func header_block(self, sid, list, end_stream):
        let block = sslhpack.encode(list)
        let chunks = []
        let o = 0
        let mx = self.peer_max_frame
        let first = true
        while true:
            let n = len(block) - o
            if n > mx:
                n = mx
            let last = o + n >= len(block)
            let fl = 0
            if last:
                fl = F_END_HEADERS
            if first:
                chunks.append(frame(T_HEADERS, fl | (F_END_STREAM if end_stream else 0), sid, block.slice(o, o + n)))
            else:
                chunks.append(frame(T_CONT, fl, sid, block.slice(o, o + n)))
            first = false
            o += n
            if last:
                break
        return sslcore.concat(chunks)

    # send body bytes on a stream, waiting for window updates as needed
    func send_data(self, st, data, end):
        let o = 0
        if len(data) == 0:
            if end:
                self.send(frame(T_DATA, F_END_STREAM, st.id, []))
            return nil
        while o < len(data):
            if st.reset != nil or self.closing and self.goaway != nil and st.id > self.goaway[0]:
                return nil
            let n = len(data) - o
            if n > self.peer_max_frame:
                n = self.peer_max_frame
            if n > st.send_win:
                n = st.send_win
            if n > self.send_win:
                n = self.send_win
            if n <= 0:
                if not self.pump(self.timeout):
                    fail("timeout waiting for flow-control credit")
                continue
            let last = end and o + n >= len(data)
            self.send(frame(T_DATA, F_END_STREAM if last else 0, st.id, data.slice(o, o + n)))
            o += n
            st.send_win -= n
            self.send_win -= n

    func close(self):
        if not self.closing:
            self.closing = true
            self.goaway_send(E_NONE, "")
        self.tls.close()

# ---- the client ----
export class Client extends Conn:
    override func init(self, tls):
        if tls.negotiated_alpn != "h2":
            fail("the connection did not negotiate h2 (ALPN: " .. to_string(tls.negotiated_alpn) .. ")")
        super(tls, "client")
        self.start()

    # start a request; returns the stream id for wait()
    func submit(self, method, authority, path, headers = [], body = nil, scheme = "https"):
        while self.open_count() >= self.peer_max_streams:
            if not self.pump(self.timeout):
                fail("timeout waiting for a free stream")
        if self.closing:
            fail("the connection is closing")
        let sid = self.next_id
        self.next_id += 2
        let list = [[":method", method], [":scheme", scheme], [":authority", authority], [":path", path]]
        let has_cl = false
        let has_ua = false
        for h in headers:
            let n = h[0].lower()
            if CONN_HEADERS[n] != nil or n == "host":
                continue
            if n == "content-length":
                has_cl = true
            if n == "user-agent":
                has_ua = true
            list.append([n, h[1]])
        if not has_ua:
            list.append(["user-agent", "SprintSSL"])
        let data = nil
        if body != nil:
            data = body if type(body) != "string" else sslcore.from_str(body)
            if not has_cl:
                list.append(["content-length", to_string(len(data))])
        let st = Stream(sid, self.peer_initial)
        self.streams[sid] = st
        self.live.append(sid)
        let has_body = data != nil and len(data) > 0
        self.send(self.header_block(sid, list, not has_body))
        if not has_body:
            st.local_end = true
        else:
            self.send_data(st, data, true)
            st.local_end = true
        return sid

    # the response of a stream started with submit()
    func wait(self, sid, ms = 30000):
        let st = self.streams[sid]
        if st == nil:
            fail("no such stream")
        while not st.remote_end and st.reset == nil:
            if self.goaway != nil and sid > self.goaway[0]:
                self.drop(sid)
                fail("the server refused the request (GOAWAY)")
            if self.closing and len(self.rbuf) == 0 and self.goaway == nil:
                fail("the connection is closing")
            if not self.pump(ms):
                fail("timeout waiting for the response")
        self.drop(sid)
        if st.reset != nil and not st.remote_end:
            fail("the stream was reset by the server (error " .. to_string(st.reset) .. ")")
        let status = 0
        let hd = {}
        for h in st.headers:
            if h[0] == ":status":
                status = to_int(h[1])
            elif hd[h[0]] == nil:
                hd[h[0]] = h[1]
            else:
                hd[h[0]] = hd[h[0]] .. (("; " if h[0] == "cookie" else ", ") .. h[1])
        return {status: status, headers: hd, header_list: st.headers, body: sslcore.concat(st.parts), trailers: st.trailers}

    func request(self, method, authority, path, headers = [], body = nil, scheme = "https"):
        return self.wait(self.submit(method, authority, path, headers, body, scheme))

    # one more frame (PING answers, SETTINGS ...) without a request in flight
    func idle(self, ms):
        return self.pump(ms)

    func ping(self, ms = 10000):
        self.send(frame(T_PING, 0, 0, [1, 2, 3, 4, 5, 6, 7, 8]))
        while true:
            let f = self.read_frame(ms)
            if f == nil:
                fail("timeout waiting for the PING answer")
            self.process(f)
            if f[0] == T_PING and (f[1] & F_ACK) != 0:
                return true

# ---- the server ----
export class Server extends Conn:
    let handler = nil
    let max_requests = 0         # 0: no limit
    override func init(self, tls, handler):
        super(tls, "server")
        self.handler = handler

    # serve requests until the peer goes away; returns the number served
    func serve(self, idle_ms = 60000):
        if not self.fill(24, idle_ms):
            fail("no HTTP/2 preface")
        let pre = sslcore.to_str(self.rbuf.slice(0, 24))
        if pre != PREFACE:
            self.conn_error(E_PROTOCOL, "bad HTTP/2 connection preface")
        self.rbuf = self.rbuf.slice(24)
        self.start()
        let served = 0
        try:
            while not self.closing or len(self.ready) > 0:
                if len(self.ready) == 0:
                    if not self.pump(idle_ms):
                        break
                while len(self.ready) > 0:
                    let sid = self.ready.remove_at(0)
                    let st = self.streams[sid]
                    if st != nil and st.reset == nil and not st.answered:
                        self.respond(st)
                        served += 1
                        self.ctrl = 0
                        if self.max_requests > 0 and served >= self.max_requests:
                            self.closing = true
        catch e:
            let why = to_string(e)
            if why.find("connection was closed", 0) < 0 and why.find("connection closed", 0) < 0:
                self.close()
                throw e
        self.close()
        return served

    func respond(self, st):
        st.answered = true
        let req = {method: nil, path: nil, authority: nil, scheme: nil, headers: {}, header_list: st.headers, body: sslcore.concat(st.parts), trailers: st.trailers}
        for h in st.headers:
            if h[0] == ":method":
                req.method = h[1]
            elif h[0] == ":path":
                req.path = h[1]
            elif h[0] == ":authority":
                req.authority = h[1]
            elif h[0] == ":scheme":
                req.scheme = h[1]
            elif req.headers[h[0]] == nil:
                req.headers[h[0]] = h[1]
            else:
                req.headers[h[0]] = req.headers[h[0]] .. (("; " if h[0] == "cookie" else ", ") .. h[1])
        let res = nil
        try:
            res = self.handler(req)
        catch e:
            res = {status: 500, headers: [["content-type", "text/plain"]], body: "internal error"}
        if res == nil:
            res = {status: 500, headers: [], body: ""}
        let body = res.body
        if body == nil:
            body = sslcore.concat([[]])
        elif type(body) == "string":
            body = sslcore.from_str(body)
        let list = [[":status", to_string(res.status)]]
        let has_cl = false
        for h in (res.headers ?? []):
            let n = h[0].lower()
            if CONN_HEADERS[n] != nil:
                continue
            if n == "content-length":
                has_cl = true
            list.append([n, h[1]])
        if not has_cl and req.method != "HEAD":
            list.append(["content-length", to_string(len(body))])
        let head_only = req.method == "HEAD"
        let has_body = len(body) > 0 and not head_only
        self.send(self.header_block(st.id, list, not has_body))
        st.local_end = true
        if has_body:
            self.send_data(st, body, true)
        if st.remote_end:
            self.drop(st.id)
