# QPACK (RFC 9204) with the dynamic table disabled (capacity 0): the static table, literals and Huffman, which every HTTP/3 peer must accept.
import sslcore
import sslhpack

const STATIC = [
    [":authority", ""],
    [":path", "/"],
    ["age", "0"],
    ["content-disposition", ""],
    ["content-length", "0"],
    ["cookie", ""],
    ["date", ""],
    ["etag", ""],
    ["if-modified-since", ""],
    ["if-none-match", ""],
    ["last-modified", ""],
    ["link", ""],
    ["location", ""],
    ["referer", ""],
    ["set-cookie", ""],
    [":method", "CONNECT"],
    [":method", "DELETE"],
    [":method", "GET"],
    [":method", "HEAD"],
    [":method", "OPTIONS"],
    [":method", "POST"],
    [":method", "PUT"],
    [":scheme", "http"],
    [":scheme", "https"],
    [":status", "103"],
    [":status", "200"],
    [":status", "304"],
    [":status", "404"],
    [":status", "503"],
    ["accept", "*/*"],
    ["accept", "application/dns-message"],
    ["accept-encoding", "gzip, deflate, br"],
    ["accept-ranges", "bytes"],
    ["access-control-allow-headers", "cache-control"],
    ["access-control-allow-headers", "content-type"],
    ["access-control-allow-origin", "*"],
    ["cache-control", "max-age=0"],
    ["cache-control", "max-age=2592000"],
    ["cache-control", "max-age=604800"],
    ["cache-control", "no-cache"],
    ["cache-control", "no-store"],
    ["cache-control", "public, max-age=31536000"],
    ["content-encoding", "br"],
    ["content-encoding", "gzip"],
    ["content-type", "application/dns-message"],
    ["content-type", "application/javascript"],
    ["content-type", "application/json"],
    ["content-type", "application/x-www-form-urlencoded"],
    ["content-type", "image/gif"],
    ["content-type", "image/jpeg"],
    ["content-type", "image/png"],
    ["content-type", "text/css"],
    ["content-type", "text/html; charset=utf-8"],
    ["content-type", "text/plain"],
    ["content-type", "text/plain;charset=utf-8"],
    ["range", "bytes=0-"],
    ["strict-transport-security", "max-age=31536000"],
    ["strict-transport-security", "max-age=31536000; includesubdomains"],
    ["strict-transport-security", "max-age=31536000; includesubdomains; preload"],
    ["vary", "accept-encoding"],
    ["vary", "origin"],
    ["x-content-type-options", "nosniff"],
    ["x-xss-protection", "1; mode=block"],
    [":status", "100"],
    [":status", "204"],
    [":status", "206"],
    [":status", "302"],
    [":status", "400"],
    [":status", "403"],
    [":status", "421"],
    [":status", "425"],
    [":status", "500"],
    ["accept-language", ""],
    ["access-control-allow-credentials", "FALSE"],
    ["access-control-allow-credentials", "TRUE"],
    ["access-control-allow-headers", "*"],
    ["access-control-allow-methods", "get"],
    ["access-control-allow-methods", "get, post, options"],
    ["access-control-allow-methods", "options"],
    ["access-control-expose-headers", "content-length"],
    ["access-control-request-headers", "content-type"],
    ["access-control-request-method", "get"],
    ["access-control-request-method", "post"],
    ["alt-svc", "clear"],
    ["authorization", ""],
    ["content-security-policy", "script-src 'none'; object-src 'none'; base-uri 'none'"],
    ["early-data", "1"],
    ["expect-ct", ""],
    ["forwarded", ""],
    ["if-range", ""],
    ["origin", ""],
    ["purpose", "prefetch"],
    ["server", ""],
    ["timing-allow-origin", "*"],
    ["upgrade-insecure-requests", "1"],
    ["user-agent", ""],
    ["x-forwarded-for", ""],
    ["x-frame-options", "deny"],
    ["x-frame-options", "sameorigin"]
]
let FULL = {}
let NAME = {}
for i in range(len(STATIC)):
    FULL[STATIC[i][0] .. "\n" .. STATIC[i][1]] = i
    if NAME[STATIC[i][0]] == nil:
        NAME[STATIC[i][0]] = i

func fail(msg):
    throw error("EQPACK", msg)

func put_int(out, first, prefix, v):
    let mx = (1 << prefix) - 1
    if v < mx:
        out.append(first | v)
        return nil
    out.append(first | mx)
    v -= mx
    while v >= 128:
        out.append((v & 127) | 128)
        v = v >> 7
    out.append(v)

func put_string(out, s, first, prefix, hbit):
    let b = sslcore.from_str(s)
    let h = sslhpack.huffman_encode(b)
    if len(h) < len(b):
        put_int(out, first | hbit, prefix, len(h))
        for x in h:
            out.append(x)
    else:
        put_int(out, first, prefix, len(b))
        for x in b:
            out.append(x)

# a header list [[name, value] ...] -> a field section (name must be lowercase)
export func encode(headers):
    let out = [0, 0]
    for h in headers:
        let name = h[0]
        let value = h[1]
        let full = FULL[name .. "\n" .. value]
        if full != nil:
            put_int(out, 0xc0, 6, full)
            continue
        let ni = NAME[name]
        if ni != nil:
            put_int(out, 0x50, 4, ni)
        else:
            put_string(out, name, 0x20, 3, 0x08)
        put_string(out, value, 0, 7, 0x80)
    return sslcore.concat([out])

func read_int(b, pos, prefix):
    if pos[0] >= len(b):
        fail("truncated field section")
    let mx = (1 << prefix) - 1
    let v = b[pos[0]] & mx
    pos[0] += 1
    if v < mx:
        return v
    let shift = 0
    while true:
        if pos[0] >= len(b):
            fail("truncated integer")
        let x = b[pos[0]]
        pos[0] += 1
        if shift > 28:
            fail("integer too large")
        v += (x & 127) << shift
        shift += 7
        if (x & 128) == 0:
            break
    return v

func read_str(b, pos, prefix, hbit):
    if pos[0] >= len(b):
        fail("truncated string")
    let huff = (b[pos[0]] & hbit) != 0
    let n = read_int(b, pos, prefix)
    if pos[0] + n > len(b):
        fail("truncated string")
    let raw = b.slice(pos[0], pos[0] + n)
    pos[0] += n
    if huff:
        raw = sslhpack.huffman_decode(raw)
    return sslcore.to_str(sslcore.concat([raw]))

# a field section -> [[name, value] ...]; throws EQPACK when it needs the dynamic table
export func decode(b, max_list = 65536):
    let pos = [0]
    let ric = read_int(b, pos, 8)
    if ric != 0:
        fail("the field section references the dynamic table")
    read_int(b, pos, 7)
    let out = []
    let size = 0
    while pos[0] < len(b):
        let c = b[pos[0]]
        let name = nil
        let value = nil
        if (c & 0x80) != 0:
            if (c & 0x40) == 0:
                fail("dynamic table reference")
            let i = read_int(b, pos, 6)
            if i >= len(STATIC):
                fail("static index out of range")
            name = STATIC[i][0]
            value = STATIC[i][1]
        elif (c & 0x40) != 0:
            if (c & 0x10) == 0:
                fail("dynamic table reference")
            let i = read_int(b, pos, 4)
            if i >= len(STATIC):
                fail("static index out of range")
            name = STATIC[i][0]
            value = read_str(b, pos, 7, 0x80)
        elif (c & 0x20) != 0:
            name = read_str(b, pos, 3, 0x08)
            value = read_str(b, pos, 7, 0x80)
        else:
            fail("dynamic table reference")
        size += len(name) + len(value) + 32
        if size > max_list:
            fail("field section too large")
        out.append([name, value])
    return out

# =====================================================================================================================================================================
# The dynamic table (RFC 9204 section 3-4). Encoder and Decoder each own a Table; instructions travel on the encoder stream (encoder -> decoder) and the decoder stream (back).
#   let d = Decoder(4096, 16);  d.encoder_data(bytes) -> bytes consumed;  d.decode_section(block, stream_id, max_list) -> [[name, value] ...] or nil while blocked;  d.take_out() -> decoder-stream bytes
#   let e = Encoder();  e.configure(peer_max_capacity, peer_blocked_streams);  e.encode(headers, stream_id) -> block;  e.take_out() -> encoder-stream bytes;  e.decoder_data(bytes) -> consumed
# The encoder only references entries the decoder has acknowledged, so its sections never block.
# =====================================================================================================================================================================
func blen(s):
    return len(sslcore.from_str(s))

class Table:
    let ents = nil               # [name, value, size] of the live entries, oldest first
    let base = 0                 # absolute index of ents[0] (= number of entries evicted)
    let size = 0
    let cap = 0
    let max_cap = 0
    func init(self, max_cap):
        self.max_cap = max_cap
        self.ents = []
    func count(self):
        return self.base + len(self.ents)
    func get(self, abs):
        if abs < self.base or abs >= self.base + len(self.ents):
            return nil
        return self.ents[abs - self.base]
    func evict_one(self):
        let e = self.ents[0]
        self.size -= e[2]
        self.ents = self.ents.slice(1)
        self.base += 1
        return e
    func set_cap(self, c):
        if c > self.max_cap:
            fail("table capacity above the maximum")
        self.cap = c
        while self.size > self.cap and len(self.ents) > 0:
            self.evict_one()
    # decoder side: evicts whatever is needed
    func insert(self, name, value):
        let sz = blen(name) + blen(value) + 32
        if sz > self.cap:
            fail("entry larger than the table")
        while self.size + sz > self.cap:
            self.evict_one()
        self.ents.append([name, value, sz])
        self.size += sz

export class Decoder:
    let table = nil
    let max_blocked = 0
    let acked = 0                # inserts the encoder has been told about
    let out = nil
    func init(self, max_cap, max_blocked):
        self.table = Table(max_cap)
        self.max_blocked = max_blocked
        self.out = []

    func take_out(self):
        let o = sslcore.concat([self.out])
        self.out = []
        return o

    func flush_increment(self):
        let n = self.table.count() - self.acked
        if n > 0:
            put_int(self.out, 0x00, 6, n)
            self.acked = self.table.count()

    # apply every complete instruction in b; returns the bytes consumed (a partial instruction waits for more data)
    func encoder_data(self, b):
        let used = 0
        let before = self.table.count()
        while used < len(b):
            let pos = [used]
            try:
                let c = b[used]
                if (c & 0x80) != 0:                                    # insert with name reference
                    let i = read_int(b, pos, 6)
                    let value = read_str(b, pos, 7, 0x80)
                    let name = nil
                    if (c & 0x40) != 0:
                        if i >= len(STATIC):
                            fail("static index out of range")
                        name = STATIC[i][0]
                    else:
                        let e = self.table.get(self.table.count() - 1 - i)
                        if e == nil:
                            fail("insert references a missing entry")
                        name = e[0]
                    self.table.insert(name, value)
                elif (c & 0x40) != 0:                                  # insert with literal name
                    let name = read_str(b, pos, 5, 0x20)
                    let value = read_str(b, pos, 7, 0x80)
                    self.table.insert(name, value)
                elif (c & 0x20) != 0:                                  # set capacity
                    self.table.set_cap(read_int(b, pos, 5))
                else:                                                  # duplicate
                    let i = read_int(b, pos, 5)
                    let e = self.table.get(self.table.count() - 1 - i)
                    if e == nil:
                        fail("duplicate of a missing entry")
                    self.table.insert(e[0], e[1])
            catch e:
                if to_string(e).contains("truncated"):
                    break
                throw e
            used = pos[0]
        if self.table.count() > before:
            self.flush_increment()
        return used

    # nil while the section needs inserts that have not arrived yet
    func decode_section(self, b, stream, max_list = 65536):
        let pos = [0]
        let enc = read_int(b, pos, 8)
        let max_entries = self.table.max_cap // 32
        let ric = 0
        if enc != 0:
            let full = 2 * max_entries
            if max_entries == 0 or enc > full:
                fail("bad required insert count")
            let max_value = self.table.count() + max_entries
            let wrapped = (max_value // full) * full
            ric = wrapped + enc - 1
            if ric > max_value:
                if ric <= full:
                    fail("bad required insert count")
                ric -= full
            if ric == 0:
                fail("bad required insert count")
        if pos[0] >= len(b):
            fail("truncated field section")
        let sign = (b[pos[0]] & 0x80) != 0
        let delta = read_int(b, pos, 7)
        if ric > self.table.count():
            return nil
        let base = 0
        if sign:
            base = ric - delta - 1
            if base < 0:
                fail("bad base")
        else:
            base = ric + delta
        let out = []
        let size = 0
        let maxref = 0
        while pos[0] < len(b):
            let c = b[pos[0]]
            let name = nil
            let value = nil
            if (c & 0x80) != 0:                                        # indexed
                let i = read_int(b, pos, 6)
                if (c & 0x40) != 0:
                    if i >= len(STATIC):
                        fail("static index out of range")
                    name = STATIC[i][0]
                    value = STATIC[i][1]
                else:
                    let a = base - 1 - i
                    let e = self.entry(a, ric)
                    name = e[0]
                    value = e[1]
                    maxref = mx(maxref, a + 1)
            elif (c & 0x40) != 0:                                      # literal with name reference
                let i = read_int(b, pos, 4)
                if (c & 0x10) != 0:
                    if i >= len(STATIC):
                        fail("static index out of range")
                    name = STATIC[i][0]
                else:
                    let a = base - 1 - i
                    name = self.entry(a, ric)[0]
                    maxref = mx(maxref, a + 1)
                value = read_str(b, pos, 7, 0x80)
            elif (c & 0x20) != 0:                                      # literal name
                name = read_str(b, pos, 3, 0x08)
                value = read_str(b, pos, 7, 0x80)
            elif (c & 0x10) != 0:                                      # indexed, post-base
                let i = read_int(b, pos, 4)
                let a = base + i
                let e = self.entry(a, ric)
                name = e[0]
                value = e[1]
                maxref = mx(maxref, a + 1)
            else:                                                      # literal, post-base name reference
                let i = read_int(b, pos, 3)
                let a = base + i
                name = self.entry(a, ric)[0]
                maxref = mx(maxref, a + 1)
                value = read_str(b, pos, 7, 0x80)
            size += blen(name) + blen(value) + 32
            if size > max_list:
                fail("field section too large")
            out.append([name, value])
        if maxref > ric:
            fail("a reference above the required insert count")
        if ric > 0:
            put_int(self.out, 0x80, 7, stream)                         # section acknowledgment
            self.acked = mx(self.acked, ric)
        return out

    func entry(self, a, ric):
        if a < 0 or a >= ric:
            fail("dynamic reference out of range")
        let e = self.table.get(a)
        if e == nil:
            fail("dynamic reference to an evicted entry")
        return e

func mx(a, b):
    return a if a > b else b

const NOINDEX = {authorization: true, cookie: true, "set-cookie": true, "content-length": true, date: true, etag: true, age: true, "last-modified": true, "if-modified-since": true, "if-none-match": true, "x-request-id": true, "proxy-authorization": true}
const NEVER = {authorization: true, cookie: true, "set-cookie": true, "proxy-authorization": true}

export class Encoder:
    let table = nil
    let known = 0                # inserts the decoder has acknowledged
    let out = nil
    let full = nil               # "name\nvalue" -> latest absolute index
    let names = nil              # name -> latest absolute index
    let refs = nil               # absolute index -> unacknowledged sections that use it
    let pend = nil               # stream -> [{ric, refs}] oldest first
    let ready = false
    let peer_blocked = 0
    let base0 = 0                # entries from this index on were inserted by the section being encoded and cannot be referenced by it
    let cur = 0                  # the stream encode() is working on
    let blocking = false         # ... and whether this section needs inserts the decoder may not have yet
    func init(self):
        self.table = Table(0)
        self.out = []
        self.full = {}
        self.names = {}
        self.refs = {}
        self.pend = {}

    func take_out(self):
        let o = sslcore.concat([self.out])
        self.out = []
        return o

    # once the peer's SETTINGS are known: use a table of min(its maximum, 4096) bytes
    func configure(self, peer_max_cap, peer_blocked):
        if self.ready:
            return nil
        self.ready = true
        self.peer_blocked = peer_blocked
        let cap = peer_max_cap if peer_max_cap < 4096 else 4096
        if cap >= 128:
            self.table.max_cap = cap
            self.table.set_cap(cap)
            put_int(self.out, 0x20, 5, cap)

    func forget(self, e, a):
        let k = e[0] .. "\n" .. e[1]
        if self.full[k] == a:
            self.full[k] = nil
        if self.names[e[0]] == a:
            self.names[e[0]] = nil

    func make_room(self, sz):
        if sz > self.table.cap:
            return false
        while self.table.size + sz > self.table.cap:
            let a = self.table.base
            if (self.refs[a] ?? 0) > 0:
                return false
            self.forget(self.table.evict_one(), a)
        return true

    # may the current section reference entry a? Acknowledged entries always; others only while the peer's blocked-stream budget allows
    func usable(self, a):
        if a == nil or a < self.table.base or a >= self.base0:
            return false
        if a < self.known or self.blocking:
            return true
        let n = 0
        for st in self.pend:
            let q = self.pend[st]
            if q != nil and st != self.cur:
                for r in q:
                    if r.ric > self.known:
                        n += 1
                        break
        let mine = false
        let q = self.pend[self.cur]
        if q != nil:
            for r in q:
                if r.ric > self.known:
                    mine = true
        if mine or n < self.peer_blocked:
            self.blocking = true
            return true
        return false

    func encode(self, headers, stream):
        let body = []
        let base = self.table.count()
        let ric = 0
        let used = []
        self.cur = stream
        self.base0 = base
        self.blocking = false
        for h in headers:
            let name = h[0]
            let value = h[1]
            let key = name .. "\n" .. value
            let never = NEVER[name] == true
            let si = FULL[key]
            if si != nil:
                put_int(body, 0xc0, 6, si)
                continue
            let di = self.full[key]
            if self.usable(di):
                put_int(body, 0x80, 6, base - 1 - di)
                ric = mx(ric, di + 1)
                used.append(di)
                continue
            if self.table.cap > 0 and NOINDEX[name] != true and di == nil and blen(value) <= 256:
                let sz = blen(name) + blen(value) + 32
                if self.make_room(sz):
                    let cnt = self.table.count()
                    let sn = NAME[name]
                    let dn = self.names[name]
                    if sn != nil:
                        put_int(self.out, 0xc0, 6, sn)
                    elif dn != nil and dn >= self.table.base:
                        put_int(self.out, 0x80, 6, cnt - 1 - dn)
                    else:
                        put_string(self.out, name, 0x40, 5, 0x20)
                    put_string(self.out, value, 0, 7, 0x80)
                    self.table.insert(name, value)
                    self.full[key] = cnt
                    self.names[name] = cnt
            let ni = NAME[name]
            let dn = self.names[name]
            if ni != nil:
                put_int(body, 0x70 if never else 0x50, 4, ni)
            elif self.usable(dn):
                put_int(body, 0x60 if never else 0x40, 4, base - 1 - dn)
                ric = mx(ric, dn + 1)
                used.append(dn)
            else:
                put_string(body, name, 0x30 if never else 0x20, 3, 0x08)
            put_string(body, value, 0, 7, 0x80)
        let head = []
        if ric > 0:
            put_int(head, 0, 8, (ric % (2 * (self.table.max_cap // 32))) + 1)
            put_int(head, 0, 7, base - ric)
            for a in used:
                self.refs[a] = (self.refs[a] ?? 0) + 1
            if self.pend[stream] == nil:
                self.pend[stream] = []
            self.pend[stream].append({ric: ric, refs: used})
        else:
            head = [0, 0]
        return sslcore.concat([head, body])

    # decoder-stream instructions: returns the bytes consumed
    func decoder_data(self, b):
        let used = 0
        while used < len(b):
            let pos = [used]
            let c = b[used]
            try:
                if (c & 0x80) != 0:
                    let s = read_int(b, pos, 7)
                    let q = self.pend[s]
                    if q == nil or len(q) == 0:
                        fail("acknowledgment of a section that was not sent")
                    let r = q[0]
                    self.pend[s] = q.slice(1)
                    self.known = mx(self.known, r.ric)
                    self.release(r.refs)
                elif (c & 0x40) != 0:
                    let s = read_int(b, pos, 6)
                    let q = self.pend[s]
                    if q != nil:
                        for r in q:
                            self.release(r.refs)
                    self.pend[s] = nil
                else:
                    let n = read_int(b, pos, 6)
                    if n == 0 or self.known + n > self.table.count():
                        fail("bad insert count increment")
                    self.known += n
            catch e:
                if to_string(e).contains("truncated"):
                    break
                throw e
            used = pos[0]
        return used

    func release(self, list):
        for a in list:
            self.refs[a] -= 1
