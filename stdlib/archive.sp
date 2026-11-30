# archive: gzip, zlib, tar, zip and xz. The containers are here in Sprint; the speed-critical parts (deflate, inflate, LZMA2, checksums) are the C module `compress`.
#
#   import archive
#   let z = archive.gzip(data, 6, "name.txt", mtime)          # a .gz file (data is a string or typed.u8); level 0..9
#   let d = archive.gunzip(z)                                 # typed.u8; every member of a multi-member file; throws error("EARCHIVE", why)
#   archive.zlib_pack(data, level)  /  archive.zlib_unpack(z)
#   archive.unxz(x)                                           # an .xz file (LZMA2; CRC32 / CRC64 / no check)
#   let es = archive.tar_list(t)                              # [{name, kind, size, mode, uid, gid, mtime, link, at}]  kind: "file", "dir", "symlink", "hardlink", "other"
#   let b = archive.tar_data(t, es[0])                        # the bytes of a file entry (typed.u8)
#   let t2 = archive.tar_build([{name: "a/b.txt", data: "hi", mode: 0o644, mtime: 0}, {name: "a", kind: "dir"}, {name: "l", kind: "symlink", link: "a/b.txt"}])
#   let zs = archive.zip_list(zbytes)                         # [{name, kind, size, csize, method, crc, mode, mtime, at}]  (no ZIP64)
#   let b2 = archive.zip_data(zbytes, zs[0])                  # checks the CRC-32
#   let z2 = archive.zip_build([{name: "a.txt", data: "hi", mtime: 0}, {name: "dir", kind: "dir"}], 6)
#   archive.detect(bytes)                                     # "gzip", "xz", "zip", "tar", "zlib" or nil
#   archive.unpack(bytes)                                     # entries (as for tar_build, with data) from a .zip, .tar, .tar.gz, .tar.xz, or a single "data" entry from .gz / .xz
import compress
import sslcore
import typed

func fail(msg):
    throw error("EARCHIVE", msg)

func as_bytes(d):
    return sslcore.from_str(d) if type(d) == "string" else d

# ---- little helpers ----
func le16(b, o):
    return b[o] | (b[o + 1] << 8)

func le32(b, o):
    return b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)

func le_bytes(v, n):
    let out = []
    for i in range(n):
        out.append((v >> (8 * i)) & 255)
    return out

# the bytes of several little-endian numbers: [[value, size], ...]
func pack_le(pairs):
    let out = []
    for pr in pairs:
        for x in le_bytes(pr[0], pr[1]):
            out.append(x)
    return out

func cat(parts):
    return sslcore.concat(parts)

func slice(b, a, e):
    return b.slice(a, e)

# ---- zlib ----
export func zlib_pack(data, level = 6):
    let b = as_bytes(data)
    let adler = compress.adler32(b)
    let head = typed.u8([0x78, 0x9c if level >= 6 else (0x01 if level == 0 else 0x5e)])
    let tail = typed.u8([(adler >> 24) & 255, (adler >> 16) & 255, (adler >> 8) & 255, adler & 255])
    return cat([head, compress.deflate(b, level), tail])

export func zlib_unpack(z):
    let b = as_bytes(z)
    if len(b) < 6 or (b[0] & 15) != 8 or ((b[0] << 8) | b[1]) % 31 != 0 or (b[1] & 32) != 0:
        fail("not a zlib stream")
    let r = compress.inflate(b, 2)
    let a = compress.adler32(r[0])
    let e = r[1]
    if e + 4 > len(b) or ((b[e] << 24) | (b[e + 1] << 16) | (b[e + 2] << 8) | b[e + 3]) != a:
        fail("zlib: checksum mismatch")
    return r[0]

# ---- gzip ----
export func gzip(data, level = 6, name = nil, mtime = 0):
    let b = as_bytes(data)
    let flags = 8 if name != nil else 0
    let head = le_bytes(0x8b1f, 2)
    head.append(8)
    head.append(flags)
    for x in le_bytes(mtime, 4):
        head.append(x)
    head.append(2 if level >= 9 else (4 if level == 1 else 0))
    head.append(3)
    let parts = [typed.u8(head)]
    if name != nil:
        parts.append(sslcore.from_str(name))
        parts.append(typed.u8([0]))
    parts.append(compress.deflate(b, level))
    parts.append(typed.u8(le_bytes(compress.crc32(b), 4)))
    parts.append(typed.u8(le_bytes(len(b), 4)))
    return cat(parts)

# the members of a gzip file: [{name, mtime, data}]
export func gunzip_members(z):
    let b = as_bytes(z)
    let pos = 0
    let out = []
    while pos < len(b):
        if len(b) - pos < 18 or b[pos] != 0x1f or b[pos + 1] != 0x8b or b[pos + 2] != 8:
            if len(out) > 0 and all_zero(b, pos):
                break                                     # padding after the last member
            fail("not a gzip file")
        let flags = b[pos + 3]
        let mtime = le32(b, pos + 4)
        let p = pos + 10
        if (flags & 4) != 0:
            p += 2 + le16(b, p)
        let name = nil
        if (flags & 8) != 0:
            let e = p
            while e < len(b) and b[e] != 0:
                e += 1
            name = compress.to_text(b, p, e)
            p = e + 1
        if (flags & 16) != 0:
            while p < len(b) and b[p] != 0:
                p += 1
            p += 1
        if (flags & 2) != 0:
            p += 2
        if p >= len(b):
            fail("gzip: truncated header")
        let r = compress.inflate(b, p)
        let e2 = r[1]
        if e2 + 8 > len(b):
            fail("gzip: truncated trailer")
        if le32(b, e2) != compress.crc32(r[0]):
            fail("gzip: CRC-32 mismatch")
        if le32(b, e2 + 4) != (len(r[0]) & 0xffffffff):
            fail("gzip: size mismatch")
        out.append({name: name, mtime: mtime, data: r[0]})
        pos = e2 + 8
    return out

func all_zero(b, from_pos):
    for i in range(from_pos, len(b)):
        if b[i] != 0:
            return false
    return true

export func gunzip(z):
    let ms = gunzip_members(z)
    if len(ms) == 1:
        return ms[0].data
    let parts = []
    for m in ms:
        parts.append(m.data)
    return cat(parts)

# ---- xz ----
export func unxz(x):
    try:
        return compress.xz_decode(as_bytes(x))
    catch e:
        fail(e.message)

# ---- tar (ustar, GNU long names, pax path / linkpath / size) ----
func field_text(b, o, n):
    let e = o
    while e < o + n and b[e] != 0:
        e += 1
    return compress.to_text(b, o, e)

func field_num(b, o, n):
    if (b[o] & 128) != 0:                                 # base-256 (GNU): sizes of 8 GiB and more
        let v = b[o] & 127
        for i in range(1, n):
            v = (v << 8) | b[o + i]
        return v
    let v = 0
    for i in range(n):
        let c = b[o + i]
        if c >= 48 and c <= 55:
            v = v * 8 + (c - 48)
        elif v > 0 or c == 0:
            if c == 0 or c == 32:
                break
    return v

# "len key=value\n" records of a pax header
func pax_records(b, a, e):
    let out = {}
    let p = a
    while p < e:
        let q = p
        let n = 0
        while q < e and b[q] >= 48 and b[q] <= 57:
            n = n * 10 + (b[q] - 48)
            q += 1
        if n <= 0 or p + n > e or b[q] != 32:
            break
        let rec = compress.to_text(b, q + 1, p + n - 1)
        let eq = rec.find("=")
        if eq >= 0:
            out[rec.slice(0, eq)] = rec.slice(eq + 1, len(rec))
        p += n
    return out

export func tar_list(t):
    let b = as_bytes(t)
    let out = []
    let pos = 0
    let long_name = nil
    let long_link = nil
    let pax = {}
    while pos + 512 <= len(b):
        if b[pos] == 0 and all_zero_block(b, pos):
            break
        let sum = 0
        for i in range(512):
            sum += 32 if (i >= 148 and i < 156) else b[pos + i]
        if sum != field_num(b, pos + 148, 8):
            fail("tar: bad header checksum at " .. to_string(pos))
        let name = field_text(b, pos, 100)
        let size = field_num(b, pos + 124, 12)
        let typ = b[pos + 156]
        let isustar = compress.to_text(b, pos + 257, pos + 262) == "ustar"
        if isustar:
            let prefix = field_text(b, pos + 345, 155)
            if prefix != "":
                name = prefix .. "/" .. name
        let at = pos + 512
        if typ == 76 or typ == 75:                        # GNU long name (L) / long link (K): the data is the name
            let txt = field_text(b, at, size)
            if typ == 76:
                long_name = txt
            else:
                long_link = txt
        elif typ == 120 or typ == 103:                    # pax header for the next entry (x) / for all (g: ignored)
            if typ == 120:
                pax = pax_records(b, at, at + size)
        else:
            if long_name != nil:
                name = long_name
            if "path" in pax:
                name = pax["path"]
            let link = field_text(b, pos + 157, 100)
            if long_link != nil:
                link = long_link
            if "linkpath" in pax:
                link = pax["linkpath"]
            if "size" in pax:
                size = to_int(pax["size"])
            let kind = "other"
            if typ == 0 or typ == 48 or typ == 55:
                kind = "file"
            elif typ == 53:
                kind = "dir"
            elif typ == 50:
                kind = "symlink"
            elif typ == 49:
                kind = "hardlink"
            if kind == "file" and name.ends_with("/"):
                kind = "dir"
            let mtime = field_num(b, pos + 136, 12)
            if "mtime" in pax:
                mtime = to_int(pax["mtime"].split(".")[0])
            out.append({name: name, kind: kind, size: size, mode: field_num(b, pos + 100, 8), uid: field_num(b, pos + 108, 8), gid: field_num(b, pos + 116, 8),
                        mtime: mtime, link: link, at: at})
            long_name = nil
            long_link = nil
            pax = {}
        pos = at + ((size + 511) // 512) * 512
    return out

func all_zero_block(b, pos):
    for i in range(512):
        if b[pos + i] != 0:
            return false
    return true

export func tar_data(t, entry):
    let b = as_bytes(t)
    if entry.at + entry.size > len(b):
        fail("tar: truncated data for " .. entry.name)
    return b.slice(entry.at, entry.at + entry.size)

func put_text(h, o, s, n):
    let bs = sslcore.from_str(s)
    for i in range(min_int(len(bs), n)):
        h[o + i] = bs[i]

func min_int(a, b):
    return a if a < b else b

func put_octal(h, o, v, n):
    let s = ""
    let x = v
    if x == 0:
        s = "0"
    while x > 0:
        s = to_string(x % 8) .. s
        x = x // 8
    while len(s) < n - 1:
        s = "0" .. s
    put_text(h, o, s, n - 1)

func pax_record(key, value):
    let body = " " .. key .. "=" .. value .. "\n"
    let n = len(sslcore.from_str(body))
    let total = n + len(to_string(n))
    if len(to_string(total)) != len(to_string(n)):
        total += 1
    return to_string(total) .. body

func tar_header(name, size, mode, mtime, typ, link, uid, gid):
    let h = typed.u8(512)
    let nb = len(sslcore.from_str(name))
    let nm = name
    let prefix = ""
    put_text(h, 0, nm, 100)
    put_octal(h, 100, mode, 8)
    put_octal(h, 108, uid, 8)
    put_octal(h, 116, gid, 8)
    put_octal(h, 124, size, 12)
    put_octal(h, 136, mtime, 12)
    for i in range(148, 156):
        h[i] = 32
    h[156] = typ
    put_text(h, 157, link, 100)
    put_text(h, 257, "ustar", 5)
    h[262] = 0
    h[263] = 48
    h[264] = 48
    let sum = 0
    for i in range(512):
        sum += h[i]
    put_octal(h, 148, sum, 7)
    h[154] = 0
    h[155] = 32
    return h

func padding(n):
    let r = n % 512
    return typed.u8(0 if r == 0 else 512 - r)

# entries: {name, data | kind: "dir" / "symlink" / "hardlink" + link, mode, mtime, uid, gid}
export func tar_build(entries):
    let parts = []
    for e in entries:
        let kind = e.kind ?? "file"
        let mode = e.mode ?? (0o755 if kind == "dir" else 0o644)
        let mtime = e.mtime ?? 0
        let uid = e.uid ?? 0
        let gid = e.gid ?? 0
        let link = e.link ?? ""
        let name = e.name
        if kind == "dir" and not name.ends_with("/"):
            name = name .. "/"
        let data = as_bytes(e.data ?? "") if kind == "file" else typed.u8(0)
        let typ = 48
        if kind == "dir":
            typ = 53
        elif kind == "symlink":
            typ = 50
        elif kind == "hardlink":
            typ = 49
        let big = len(sslcore.from_str(name)) > 100 or len(sslcore.from_str(link)) > 100
        if big:                                           # a pax header carries the long names
            let recs = ""
            if len(sslcore.from_str(name)) > 100:
                recs = recs .. pax_record("path", name)
            if len(sslcore.from_str(link)) > 100:
                recs = recs .. pax_record("linkpath", link)
            let rb = sslcore.from_str(recs)
            parts.append(tar_header("pax_header", len(rb), 0o644, 0, 120, "", 0, 0))
            parts.append(rb)
            parts.append(padding(len(rb)))
        parts.append(tar_header(name, len(data), mode, mtime, typ, link, uid, gid))
        if len(data) > 0:
            parts.append(data)
            parts.append(padding(len(data)))
    parts.append(typed.u8(1024))
    return cat(parts)

# ---- zip (no ZIP64, no encryption) ----
func dos_time(unix):
    let days = unix // 86400
    let secs = unix % 86400
    let z = days + 719468                                  # civil date from the day count (Howard Hinnant's algorithm)
    let era = z // 146097
    let doe = z - era * 146097
    let yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
    let y = yoe + era * 400
    let doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
    let mp = (5 * doy + 2) // 153
    let d = doy - (153 * mp + 2) // 5 + 1
    let m = mp + 3 if mp < 10 else mp - 9
    if m <= 2:
        y += 1
    if y < 1980:
        y = 1980
        m = 1
        d = 1
    return [((y - 1980) << 9) | (m << 5) | d, ((secs // 3600) << 11) | (((secs % 3600) // 60) << 5) | ((secs % 60) // 2)]

func unix_from_dos(date, tm):
    let y = ((date >> 9) & 127) + 1980
    let m = (date >> 5) & 15
    let d = date & 31
    if m < 1:
        m = 1
    if d < 1:
        d = 1
    let yy = y - 1 if m <= 2 else y
    let era = yy // 400
    let yoe = yy - era * 400
    let mp = m - 3 if m > 2 else m + 9
    let doy = (153 * mp + 2) // 5 + d - 1
    let doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
    let days = era * 146097 + doe - 719468
    return days * 86400 + ((tm >> 11) & 31) * 3600 + ((tm >> 5) & 63) * 60 + (tm & 31) * 2

export func zip_list(z):
    let b = as_bytes(z)
    let n = len(b)
    let eocd = -1
    let i = n - 22
    while i >= 0 and i >= n - 22 - 65535:
        if b[i] == 0x50 and b[i + 1] == 0x4b and b[i + 2] == 5 and b[i + 3] == 6:
            eocd = i
            break
        i -= 1
    if eocd < 0:
        fail("zip: no end of central directory")
    let count = le16(b, eocd + 10)
    let cd = le32(b, eocd + 16)
    if count == 0xffff or cd == 0xffffffff:
        fail("zip: ZIP64 is not supported")
    let out = []
    let p = cd
    for k in range(count):
        if p + 46 > n or le32(b, p) != 0x02014b50:
            fail("zip: bad central directory")
        let flags = le16(b, p + 8)
        let method = le16(b, p + 10)
        let nl = le16(b, p + 28)
        let xl = le16(b, p + 30)
        let cl = le16(b, p + 32)
        let name = compress.to_text(b, p + 46, p + 46 + nl)
        let ext = le32(b, p + 38)
        let by = b[p + 5]
        let mode = (ext >> 16) & 0xffff if by == 3 else 0
        let kind = "dir" if name.ends_with("/") else "file"
        if by == 3 and (mode & 0o170000) == 0o120000:
            kind = "symlink"
        out.append({name: name, kind: kind, size: le32(b, p + 24), csize: le32(b, p + 20), method: method, crc: le32(b, p + 16), mode: mode,
                    mtime: unix_from_dos(le16(b, p + 14), le16(b, p + 12)), at: le32(b, p + 42), flags: flags})
        p += 46 + nl + xl + cl
    return out

export func zip_data(z, entry):
    let b = as_bytes(z)
    let p = entry.at
    if p + 30 > len(b) or le32(b, p) != 0x04034b50:
        fail("zip: bad local header for " .. entry.name)
    let start = p + 30 + le16(b, p + 26) + le16(b, p + 28)
    if start + entry.csize > len(b):
        fail("zip: truncated data for " .. entry.name)
    let data = nil
    if entry.method == 0:
        data = b.slice(start, start + entry.csize)
    elif entry.method == 8:
        try:
            data = compress.inflate(b.slice(start, start + entry.csize))[0]
        catch e:
            fail(e.message)
    else:
        fail("zip: unsupported compression method " .. to_string(entry.method))
    if len(data) != entry.size or compress.crc32(data) != entry.crc:
        fail("zip: CRC-32 mismatch for " .. entry.name)
    return data

export func zip_build(entries, level = 6):
    let parts = []
    let central = []
    let off = 0
    for e in entries:
        let kind = e.kind ?? "file"
        let name = e.name
        if kind == "dir" and not name.ends_with("/"):
            name = name .. "/"
        let data = as_bytes(e.data ?? "") if kind == "file" else typed.u8(0)
        if kind == "symlink":
            data = as_bytes(e.link ?? "")
        let crc = compress.crc32(data)
        let method = 0
        let body = data
        if level > 0 and len(data) > 0:
            let d = compress.deflate(data, level)
            if len(d) < len(data):
                body = d
                method = 8
        let nb = sslcore.from_str(name)
        let dt = dos_time(e.mtime ?? 0)
        let mode = e.mode ?? (0o755 if kind == "dir" else 0o644)
        if kind == "symlink":
            mode = 0o120777
        elif kind == "dir":
            mode = mode | 0o040000
        else:
            mode = mode | 0o100000
        let flags = 0x800
        let lh = [0x50, 0x4b, 3, 4, 20, 0, flags & 255, flags >> 8, method, 0]
        for x in pack_le([[dt[1], 2], [dt[0], 2], [crc, 4], [len(body), 4], [len(data), 4], [len(nb), 2], [0, 2]]):
            lh.append(x)
        parts.append(typed.u8(lh))
        parts.append(nb)
        parts.append(body)
        let ch = [0x50, 0x4b, 1, 2, 20, 3, 20, 0, flags & 255, flags >> 8, method, 0]
        for x in pack_le([[dt[1], 2], [dt[0], 2], [crc, 4], [len(body), 4], [len(data), 4], [len(nb), 2], [0, 2], [0, 2], [0, 2], [0, 2], [mode << 16, 4], [off, 4]]):
            ch.append(x)
        central.append(typed.u8(ch))
        central.append(nb)
        off += len(lh) + len(nb) + len(body)
    let cd = cat(central)
    let end = [0x50, 0x4b, 5, 6, 0, 0, 0, 0]
    for x in pack_le([[len(entries), 2], [len(entries), 2], [len(cd), 4], [off, 4], [0, 2]]):
        end.append(x)
    parts.append(cd)
    parts.append(typed.u8(end))
    return cat(parts)

# ---- detection and a general unpack ----
export func detect(t):
    let b = as_bytes(t)
    if len(b) >= 3 and b[0] == 0x1f and b[1] == 0x8b:
        return "gzip"
    if len(b) >= 6 and b[0] == 0xfd and b[1] == 0x37 and b[2] == 0x7a and b[3] == 0x58 and b[4] == 0x5a:
        return "xz"
    if len(b) >= 4 and b[0] == 0x50 and b[1] == 0x4b and (b[2] == 3 or b[2] == 5):
        return "zip"
    if len(b) >= 262 and compress.to_text(b, 257, 262) == "ustar":
        return "tar"
    if len(b) >= 2 and (b[0] & 15) == 8 and ((b[0] << 8) | b[1]) % 31 == 0:
        return "zlib"
    return nil

# the files of an archive: [{name, kind, mode, mtime, link, data}]. A .gz / .xz that holds a tar is looked into.
export func unpack(t):
    let b = as_bytes(t)
    let k = detect(b)
    if k == "gzip" or k == "xz":
        let inner = gunzip(b) if k == "gzip" else unxz(b)
        let ik = detect(inner)
        if ik == "tar" or ik == "zip":
            return unpack(inner)
        return [{name: "data", kind: "file", mode: 0o644, mtime: 0, link: "", data: inner}]
    let out = []
    if k == "tar":
        for e in tar_list(b):
            out.append({name: e.name, kind: e.kind, mode: e.mode, mtime: e.mtime, link: e.link, data: tar_data(b, e) if e.kind == "file" else typed.u8(0)})
        return out
    if k == "zip":
        for e in zip_list(b):
            let d = zip_data(b, e) if e.kind != "dir" else typed.u8(0)
            out.append({name: e.name, kind: e.kind, mode: e.mode, mtime: e.mtime, link: compress.to_text(d) if e.kind == "symlink" else "", data: d})
        return out
    fail("unknown archive format")
