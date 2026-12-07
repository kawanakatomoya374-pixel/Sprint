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
