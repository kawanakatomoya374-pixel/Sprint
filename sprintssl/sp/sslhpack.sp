# sslhpack: HPACK header compression for HTTP/2 (RFC 7541)
#
#   let enc = sslhpack.encode(headers)                    # headers: array of [name, value] (lower-case names); a byte string
#   let dec = sslhpack.Decoder(4096, 65536)               # dynamic table limit, header list size limit
#   let list = dec.decode(bytes)                          # array of [name, value]; throws error("EHPACK", why)
#
# The encoder only uses the static table and literals (never grows the peer's dynamic table), so it is stateless; the decoder implements the whole format.
import sslcore

const STATIC = [
    [":authority", ""],
    [":method", "GET"],
    [":method", "POST"],
    [":path", "/"],
    [":path", "/index.html"],
    [":scheme", "http"],
    [":scheme", "https"],
    [":status", "200"],
    [":status", "204"],
    [":status", "206"],
    [":status", "304"],
    [":status", "400"],
    [":status", "404"],
    [":status", "500"],
    ["accept-charset", ""],
    ["accept-encoding", "gzip, deflate"],
    ["accept-language", ""],
    ["accept-ranges", ""],
    ["accept", ""],
    ["access-control-allow-origin", ""],
    ["age", ""],
    ["allow", ""],
    ["authorization", ""],
    ["cache-control", ""],
    ["content-disposition", ""],
    ["content-encoding", ""],
    ["content-language", ""],
    ["content-length", ""],
    ["content-location", ""],
    ["content-range", ""],
    ["content-type", ""],
    ["cookie", ""],
    ["date", ""],
    ["etag", ""],
    ["expect", ""],
    ["expires", ""],
    ["from", ""],
    ["host", ""],
    ["if-match", ""],
    ["if-modified-since", ""],
    ["if-none-match", ""],
    ["if-range", ""],
    ["if-unmodified-since", ""],
    ["last-modified", ""],
    ["link", ""],
    ["location", ""],
    ["max-forwards", ""],
    ["proxy-authenticate", ""],
    ["proxy-authorization", ""],
    ["range", ""],
    ["referer", ""],
    ["refresh", ""],
    ["retry-after", ""],
    ["server", ""],
    ["set-cookie", ""],
    ["strict-transport-security", ""],
    ["transfer-encoding", ""],
    ["user-agent", ""],
    ["vary", ""],
    ["via", ""],
    ["www-authenticate", ""]
]
const CODES = [
    0x1ff8, 0x7fffd8, 0xfffffe2, 0xfffffe3, 0xfffffe4, 0xfffffe5, 0xfffffe6, 0xfffffe7, 0xfffffe8, 0xffffea, 0x3ffffffc, 0xfffffe9, 0xfffffea, 0x3ffffffd, 0xfffffeb, 0xfffffec,
    0xfffffed, 0xfffffee, 0xfffffef, 0xffffff0, 0xffffff1, 0xffffff2, 0x3ffffffe, 0xffffff3, 0xffffff4, 0xffffff5, 0xffffff6, 0xffffff7, 0xffffff8, 0xffffff9, 0xffffffa, 0xffffffb,
    0x14, 0x3f8, 0x3f9, 0xffa, 0x1ff9, 0x15, 0xf8, 0x7fa, 0x3fa, 0x3fb, 0xf9, 0x7fb, 0xfa, 0x16, 0x17, 0x18,
    0x0, 0x1, 0x2, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0x5c, 0xfb, 0x7ffc, 0x20, 0xffb, 0x3fc,
    0x1ffa, 0x21, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a,
    0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x70, 0x71, 0x72, 0xfc, 0x73, 0xfd, 0x1ffb, 0x7fff0, 0x1ffc, 0x3ffc, 0x22,
    0x7ffd, 0x3, 0x23, 0x4, 0x24, 0x5, 0x25, 0x26, 0x27, 0x6, 0x74, 0x75, 0x28, 0x29, 0x2a, 0x7,
    0x2b, 0x76, 0x2c, 0x8, 0x9, 0x2d, 0x77, 0x78, 0x79, 0x7a, 0x7b, 0x7ffe, 0x7fc, 0x3ffd, 0x1ffd, 0xffffffc,
    0xfffe6, 0x3fffd2, 0xfffe7, 0xfffe8, 0x3fffd3, 0x3fffd4, 0x3fffd5, 0x7fffd9, 0x3fffd6, 0x7fffda, 0x7fffdb, 0x7fffdc, 0x7fffdd, 0x7fffde, 0xffffeb, 0x7fffdf,
    0xffffec, 0xffffed, 0x3fffd7, 0x7fffe0, 0xffffee, 0x7fffe1, 0x7fffe2, 0x7fffe3, 0x7fffe4, 0x1fffdc, 0x3fffd8, 0x7fffe5, 0x3fffd9, 0x7fffe6, 0x7fffe7, 0xffffef,
    0x3fffda, 0x1fffdd, 0xfffe9, 0x3fffdb, 0x3fffdc, 0x7fffe8, 0x7fffe9, 0x1fffde, 0x7fffea, 0x3fffdd, 0x3fffde, 0xfffff0, 0x1fffdf, 0x3fffdf, 0x7fffeb, 0x7fffec,
    0x1fffe0, 0x1fffe1, 0x3fffe0, 0x1fffe2, 0x7fffed, 0x3fffe1, 0x7fffee, 0x7fffef, 0xfffea, 0x3fffe2, 0x3fffe3, 0x3fffe4, 0x7ffff0, 0x3fffe5, 0x3fffe6, 0x7ffff1,
    0x3ffffe0, 0x3ffffe1, 0xfffeb, 0x7fff1, 0x3fffe7, 0x7ffff2, 0x3fffe8, 0x1ffffec, 0x3ffffe2, 0x3ffffe3, 0x3ffffe4, 0x7ffffde, 0x7ffffdf, 0x3ffffe5, 0xfffff1, 0x1ffffed,
    0x7fff2, 0x1fffe3, 0x3ffffe6, 0x7ffffe0, 0x7ffffe1, 0x3ffffe7, 0x7ffffe2, 0xfffff2, 0x1fffe4, 0x1fffe5, 0x3ffffe8, 0x3ffffe9, 0xffffffd, 0x7ffffe3, 0x7ffffe4, 0x7ffffe5,
    0xfffec, 0xfffff3, 0xfffed, 0x1fffe6, 0x3fffe9, 0x1fffe7, 0x1fffe8, 0x7ffff3, 0x3fffea, 0x3fffeb, 0x1ffffee, 0x1ffffef, 0xfffff4, 0xfffff5, 0x3ffffea, 0x7ffff4,
    0x3ffffeb, 0x7ffffe6, 0x3ffffec, 0x3ffffed, 0x7ffffe7, 0x7ffffe8, 0x7ffffe9, 0x7ffffea, 0x7ffffeb, 0xffffffe, 0x7ffffec, 0x7ffffed, 0x7ffffee, 0x7ffffef, 0x7fffff0, 0x3ffffee
]
const LENS = [
    13, 23, 28, 28, 28, 28, 28, 28, 28, 24, 30, 28, 28, 30, 28, 28,
    28, 28, 28, 28, 28, 28, 30, 28, 28, 28, 28, 28, 28, 28, 28, 28,
    6, 10, 10, 12, 13, 6, 8, 11, 10, 10, 8, 11, 8, 6, 6, 6,
    5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 7, 8, 15, 6, 12, 10,
    13, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 8, 7, 8, 13, 19, 13, 14, 6,
    15, 5, 6, 5, 6, 5, 6, 6, 6, 5, 7, 7, 6, 6, 6, 5,
    6, 7, 6, 5, 5, 6, 7, 7, 7, 7, 7, 15, 11, 14, 13, 28,
    20, 22, 20, 20, 22, 22, 22, 23, 22, 23, 23, 23, 23, 23, 24, 23,
    24, 24, 22, 23, 24, 23, 23, 23, 23, 21, 22, 23, 22, 23, 23, 24,
    22, 21, 20, 22, 22, 23, 23, 21, 23, 22, 22, 24, 21, 22, 23, 23,
    21, 21, 22, 21, 23, 22, 23, 23, 20, 22, 22, 22, 23, 22, 22, 23,
    26, 26, 20, 19, 22, 23, 22, 25, 26, 26, 26, 27, 27, 26, 24, 25,
    19, 21, 26, 27, 27, 26, 27, 24, 21, 21, 26, 26, 28, 27, 27, 27,
    20, 24, 20, 21, 22, 21, 21, 23, 22, 22, 25, 25, 24, 24, 26, 23,
    26, 27, 26, 26, 27, 27, 27, 27, 27, 28, 27, 27, 27, 27, 27, 26
]
const SENSITIVE = {authorization: true, cookie: true, "set-cookie": true, "proxy-authorization": true}

let HUF = {}
let STATIC_FULL = {}
let STATIC_NAME = {}
for i in range(len(CODES)):
    HUF[(LENS[i] << 32) | CODES[i]] = i
for i in range(len(STATIC)):
    let e = STATIC[i]
    if STATIC_FULL[e[0] .. "\n" .. e[1]] == nil:
        STATIC_FULL[e[0] .. "\n" .. e[1]] = i + 1
    if STATIC_NAME[e[0]] == nil:
        STATIC_NAME[e[0]] = i + 1

func fail(msg):
    throw error("EHPACK", msg)

export func huffman_encode(b):
    let out = []
    let acc = 0
    let nbits = 0
    for x in b:
        acc = (acc << LENS[x]) | CODES[x]
        nbits += LENS[x]
        while nbits >= 8:
            out.append((acc >> (nbits - 8)) & 255)
            nbits -= 8
        acc = acc & ((1 << nbits) - 1)
    if nbits > 0:
        out.append(((acc << (8 - nbits)) | ((1 << (8 - nbits)) - 1)) & 255)
    return out

func huffman_len(b):
    let n = 0
    for x in b:
        n += LENS[x]
    return (n + 7) // 8

export func huffman_decode(b):
    let out = []
    let code = 0
    let n = 0
    for x in b:
        for k in range(7, -1, -1):
            code = (code << 1) | ((x >> k) & 1)
            n += 1
            let s = HUF[(n << 32) | code]
            if s != nil:
                out.append(s)
                code = 0
                n = 0
            elif n >= 30:
                fail("invalid Huffman code")
    if n > 7 or code != (1 << n) - 1:
        fail("invalid Huffman padding")
    return out

# an integer with an N-bit prefix (RFC 7541 5.1); first is the byte's flag bits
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

func put_string(out, s):
    let b = sslcore.from_str(s)
    let hl = huffman_len(b)
    if hl < len(b):
        put_int(out, 128, 7, hl)
        for x in huffman_encode(b):
            out.append(x)
    else:
        put_int(out, 0, 7, len(b))
        for x in b:
            out.append(x)

export func encode(headers):
    let out = []
    for h in headers:
        let name = h[0]
        let value = h[1]
        let full = STATIC_FULL[name .. "\n" .. value]
        if full != nil and SENSITIVE[name] == nil:
            put_int(out, 128, 7, full)
            continue
        let flag = 16 if SENSITIVE[name] != nil else 0          # never indexed for secrets
        let ni = STATIC_NAME[name]
        if ni != nil:
            put_int(out, flag, 4, ni)
        else:
            put_int(out, flag, 4, 0)
            put_string(out, name)
        put_string(out, value)
    return sslcore.concat([out])

export class Decoder:
    let table = nil              # dynamic table, newest first: [name, value]
    let size = 0
    let limit = 4096             # the current dynamic table size
    let max_limit = 4096         # the largest size the peer may announce (our SETTINGS_HEADER_TABLE_SIZE)
    let max_list = 65536
    func init(self, max_table, max_list):
        self.table = []
        self.limit = max_table
        self.max_limit = max_table
        self.max_list = max_list

    func evict(self, room):
        while len(self.table) > 0 and self.size + room > self.limit:
            let e = self.table.remove_at(len(self.table) - 1)
            self.size -= len(e[0]) + len(e[1]) + 32

    func add(self, name, value):
        let room = len(name) + len(value) + 32
        self.evict(room)
        if room > self.limit:
            return nil                                           # larger than the table: the table is emptied and the entry dropped
        self.table.insert(0, [name, value])
        self.size += room

    func entry(self, idx):
        if idx == 0:
            fail("index 0")
        if idx <= len(STATIC):
            return STATIC[idx - 1]
        let d = idx - len(STATIC) - 1
        if d >= len(self.table):
            fail("index beyond the table")
        return self.table[d]

    func read_int(self, b, pos, prefix):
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
            if x < 128:
                break
        return v

    func read_string(self, b, pos):
        if pos[0] >= len(b):
            fail("truncated string")
        let huff = (b[pos[0]] & 128) != 0
        let n = self.read_int(b, pos, 7)
        if n > len(b) - pos[0] or n > self.max_list:
            fail("string too long")
        let raw = b.slice(pos[0], pos[0] + n)
        pos[0] += n
        if huff:
            raw = huffman_decode(raw)
        return sslcore.to_str(sslcore.concat([raw]))

    func decode(self, b):
        let pos = [0]
        let out = []
        let total = 0
        let first = true
        while pos[0] < len(b):
            let x = b[pos[0]]
            if (x & 128) != 0:
                let e = self.entry(self.read_int(b, pos, 7))
                out.append([e[0], e[1]])
            elif (x & 192) == 64 or (x & 240) == 0 or (x & 240) == 16:
                let prefix = 6 if (x & 192) == 64 else 4
                let idx = self.read_int(b, pos, prefix)
                let name = nil
                if idx == 0:
                    name = self.read_string(b, pos)
                else:
                    name = self.entry(idx)[0]
                let value = self.read_string(b, pos)
                out.append([name, value])
                if (x & 192) == 64:
                    self.add(name, value)
            elif (x & 224) == 32:
                if not first:
                    fail("table size update after a header")
                let n = self.read_int(b, pos, 5)
                if n > self.max_limit:
                    fail("table size update too large")
                self.limit = n
                self.evict(0)
                continue
            else:
                fail("bad representation")
            first = false
            let e = out[len(out) - 1]
            total += len(e[0]) + len(e[1]) + 32
            if total > self.max_list:
                fail("header list too large")
        return out
