# ---- picture files that image.sp does not know: TGA, Radiance HDR, OpenEXR ----
# TGA: true colour, grey and palettes, plain or run-length coded: [w, h, rgba] or nil when it is none
func tga_ok(b):
    if len(b) < 18 or b[1] > 1:
        return false
    let kind = b[2]
    let bits = b[16]
    if b[1] == 1:
        if kind != 1 and kind != 9 or b[7] not in [8, 15, 16, 24, 32] or bits != 8 and bits != 16:
            return false
    elif kind not in [2, 3, 10, 11]:
        return false
    return (b[12] | b[13] << 8) > 0 and (b[14] | b[15] << 8) > 0 and bits in [8, 15, 16, 24, 32]
func read_tga(b):
    let w = b[12] | b[13] << 8
    let h = b[14] | b[15] << 8
    let kind = b[2] & 7
    let packed = b[2] >= 8
    let bits = b[16]
    let at = 18 + b[0]
    let out = typed.u8(w * h * 4)
    let count = b[5] | b[6] << 8
    let first = b[3] | b[4] << 8
    let entry = (b[7] + 7) // 8
    let pal = nil
    if b[1] == 1:
        at += first * entry
        pal = typed.u8((count + 1) * 4)
        if at + count * entry > len(b):
            fail("Could not decode image with stb_image (bad palette).")
        for i in range(count):
            tga_pixel(b, at + i * entry, b[7], false, pal, i * 4)
        at += count * entry
    let size = (bits + 7) // 8
    let px = typed.u8(4)
    let left = 0
    let raw = true
    let have = false
    for i in range(w * h):
        if packed:
            if left == 0:
                let c = b[at] if at < len(b) else 0
                at += 1
                left = (c & 127) + 1
                raw = c < 128
                have = false
            left -= 1
        if not packed or raw or not have:
            if at + size > len(b):
                px.fill(0)
            elif pal != nil:
                let k = b[at] if size == 1 else b[at] | b[at + 1] << 8
                k = 0 if k >= count else k
                for j in range(4):
                    px[j] = pal[k * 4 + j]
            else:
                tga_pixel(b, at, bits, kind == 3, px, 0)
            at += size
            have = true
        let y = i // w
        let o = ((y if b[17] & 0x20 != 0 else h - 1 - y) * w + i % w) * 4
        out[o] = px[0]
        out[o + 1] = px[1]
        out[o + 2] = px[2]
        out[o + 3] = px[3]
    return [w, h, out]
func tga_pixel(b, at, bits, grey, out, o):
    out[o + 3] = 255
    if bits == 8:
        out[o] = b[at]
        out[o + 1] = b[at]
        out[o + 2] = b[at]
    elif bits == 16 and grey:
        out[o] = b[at]
        out[o + 1] = b[at]
        out[o + 2] = b[at]
        out[o + 3] = b[at + 1]
    elif bits <= 16:
        let v = b[at] | b[at + 1] << 8
        out[o] = (v >> 10 & 31) * 255 // 31
        out[o + 1] = (v >> 5 & 31) * 255 // 31
        out[o + 2] = (v & 31) * 255 // 31
    else:
        out[o] = b[at + 2]
        out[o + 1] = b[at + 1]
        out[o + 2] = b[at]
        if bits == 32:
            out[o + 3] = b[at + 3]

# Radiance: red, green, blue with a common exponent; floats of rgba32f
func hdr_ok(b):
    return has_bytes(b, 0, [35, 63, 82, 65, 68, 73, 65, 78, 67, 69, 10]) or has_bytes(b, 0, [35, 63, 82, 71, 66, 69, 10])
func read_hdr(b):
    let at = 0
    let good = false
    func line():
        let s = at
        while at < len(b) and b[at] != 10:
            at += 1
        let t = _ldata.text(b, s, at)
        at += 1
        return t
    line()
    while at < len(b):
        let l = line()
        if l == "":
            break
        good = good or l == "FORMAT=32-bit_rle_rgbe"
    let part = line().split(" ")
    if not good or len(part) < 4 or part[0] != "-Y" or part[2] != "+X":
        fail("Could not decode image with stb_image (unsupported format).")
    let h = to_int(part[1])
    let w = to_int(part[3])
    let out = typed.f32(w * h * 4)
    let row = typed.u8(w * 4)
    let coded = w >= 8 and w < 32768 and has_bytes(b, at, [2, 2]) and b[at + 2] < 128
    for y in range(h):
        if not coded:
            if at + w * 4 > len(b):
                fail("Could not decode image with stb_image (truncated).")
            for i in range(w * 4):
                row[i] = b[at + i]
            at += w * 4
        else:
            if at + 4 > len(b) or b[at + 2] << 8 | b[at + 3] != w:
                fail("Could not decode image with stb_image (invalid decoded scanline length).")
            at += 4
            for c in range(4):
                let x = 0
                while x < w:
                    if at + 1 >= len(b):
                        fail("Could not decode image with stb_image (corrupt).")
                    let n = b[at]
                    at += 1
                    let same = n > 128
                    n = n - 128 if same else n
                    if n == 0 or n > w - x or at + (1 if same else n) > len(b):
                        fail("Could not decode image with stb_image (corrupt).")
                    for i in range(n):
                        row[(x + i) * 4 + c] = b[at if same else at + i]
                    at += 1 if same else n
                    x += n
        for x in range(w):
            let e = row[x * 4 + 3]
            let f = 2.0 ** (e - 136) if e != 0 else 0.0
            let o = (y * w + x) * 4
            out[o] = row[x * 4] * f
            out[o + 1] = row[x * 4 + 1] * f
            out[o + 2] = row[x * 4 + 2] * f
            out[o + 3] = 1.0
    return [w, h, out]

# OpenEXR: one part of scan lines, plain, RLE, ZIP or PIZ; halves (rgba16f) or floats (rgba32f)
func exr_ok(b):
    return has_bytes(b, 0, [0x76, 0x2f, 0x31, 0x01])
func read_exr(b):
    if len(b) < 9 or b[4] != 2:
        fail("Could not parse EXR image header.")
    if b[5] & 0x1a != 0:
        fail("Multi-part, tiled, and non-image EXR files are not supported.")
    let bad = "Could not decode EXR image: Invalid/Corrupted data found when decoding pixels."
    let at = 8
    func name():
        let s = at
        while at < len(b) and b[at] != 0:
            at += 1
        at += 1
        return _ldata.text(b, s, min2(at - 1, len(b)))
    let chans = []
    let pack = 0
    let box = nil
    let order = 0
    while true:
        let k = name()
        if k == "":
            break
        name()
        if at + 4 > len(b):
            fail("Could not parse EXR image header: Insufficient data size for attribute.")
        let n = u32_at(b, at)
        at += 4
        let next = at + n
        if next > len(b):
            fail("Could not parse EXR image header: Insufficient data size for attribute.")
        if k == "channels":
            while at < next:
                let c = name()
                if c == "":
                    break
                chans.append([c, u32_at(b, at)])
                at += 16
        elif k == "compression":
            pack = b[at]
            if pack > 4:
                fail("Could not parse EXR image header: Unknown compression type.")
        elif k == "dataWindow":
            box = [int_at(b, at), int_at(b, at + 4), int_at(b, at + 8), int_at(b, at + 12)]
        elif k == "lineOrder":
            order = b[at]
        at = next
    if box == nil or len(chans) == 0:
        fail("Could not parse EXR image header: \"channels\" attribute not found in the header.")
    let w = box[2] - box[0] + 1
    let h = box[3] - box[1] + 1
    if w <= 0 or h <= 0:
        fail("Could not decode EXR image: Invalid data width or data height.")
    let kind = chans[0][1]
    for c in chans:
        if c[1] != kind:
            fail("Could not decode EXR image: all channels must have the same data type.")
    if kind != 1 and kind != 2:
        fail("Could not decode EXR image: unknown pixel format.")
    let size = 2 * kind
    let lines = [1, 1, 1, 16, 32][pack]
    let blocks = (h + lines - 1) // lines
    let out = typed.u8(w * h * 4 * size)
    let to = [{"R": 0, "G": 1, "B": 2, "A": 3}[c[0][0:1]] ?? -1 for c in chans]
    if 3 not in to:      # nothing says how opaque: 1.0
        for i in range(w * h):
            let o = (i * 4 + 3) * size
            out[o + size - 1] = 0x3c if kind == 1 else 0x3f
            if kind == 2:
                out[o + 2] = 0x80
    for k in range(blocks):
        if at + k * 8 + 8 > len(b):
            fail(bad)
        let p = u32_at(b, at + k * 8)
        if p + 8 > len(b):
            fail("Could not decode EXR image: Invalid offset value in DecodeEXRImage.")
        let y0 = int_at(b, p) - box[1]
        let n = u32_at(b, p + 4)
        let rows = min2(lines, h - y0)
        if y0 < 0 or rows <= 0 or p + 8 + n > len(b):
            fail(bad)
        let want = rows * w * size * len(chans)
        let d = b.slice(p + 8, p + 8 + n)
        if n != want:
            if pack == 1:
                d = exr_plain(exr_runs(d, want))
            elif pack == 2 or pack == 3:
                d = exr_plain(images.inflate(d, 0, true))
            elif pack == 4:
                d = exr_piz(d, want, len(chans), w, rows, kind)
            if len(d) < want:
                fail(bad)
        for y in range(rows):
            let row = y0 + y if order == 0 else h - 1 - (y0 + y)
            for c in range(len(chans)):
                if to[c] < 0:
                    continue
                let s = (y * len(chans) + c) * w * size
                let o = (row * w * 4 + to[c]) * size
                for x in range(w):
                    for i in range(size):
                        out[o + x * 4 * size + i] = d[s + x * size + i]
    return ["rgba16f" if kind == 1 else "rgba32f", w, h, out]
func int_at(b, i):
    let v = u32_at(b, i)
    return v - 4294967296 if v >= 2147483648 else v
func exr_runs(d, want):
    let out = typed.u8(want)
    let n = 0
    let at = 0
    while at < len(d):
        let c = d[at]
        at += 1
        let same = c < 128
        c = c + 1 if same else 256 - c
        if n + c > want or at + (1 if same else c) > len(d):
            fail("Could not decode EXR image: Invalid/Corrupted data found when decoding pixels.")
        for i in range(c):
            out[n + i] = d[at if same else at + i]
        at += 1 if same else c
        n += c
    return out
# the differences added up, and the two halves of the bytes woven together
func exr_plain(d):
    let n = len(d)
    for i in range(1, n):
        d[i] = (d[i - 1] + d[i] + 128) & 255
    let out = typed.u8(n)
    let half = (n + 1) // 2
    for i in range(n):
        out[i] = d[i >> 1 if i & 1 == 0 else half + (i >> 1)]
    return out
# PIZ (OpenEXR): a table of the values that occur, a wavelet transform and Huffman codes
func exr_piz(d, want, chans, w, rows, words):
    let bad = "Could not decode EXR image: Invalid/Corrupted data found when decoding pixels."
    let lo = d[0] | d[1] << 8
    let hi = d[2] | d[3] << 8
    let at = 4
    if hi >= 8192 or at + max2(hi - lo + 1, 0) + 24 > len(d):
        fail(bad)
    let lut = typed.i32(65536)
    let top = 0
    if lo <= hi:
        for i in range(lo, hi + 1):
            for k in range(8):
                if d[at + i - lo] >> k & 1 != 0 and i * 8 + k > 0:
                    top += 1
                    lut[top] = i * 8 + k
        at += hi - lo + 1
    let n = want // 2
    let v = exr_huffman(d, at + 4, n)
    let cell = w * rows * words
    for c in range(chans):
        for j in range(words):
            exr_waves(v, c * cell + j, w, words, rows, w * words, top)
    let out = typed.u8(want)
    let o = 0
    for y in range(rows):
        for c in range(chans):
            let s = c * cell + y * w * words
            for i in range(w * words):
                let x = lut[v[s + i]]
                out[o] = x & 255
                out[o + 1] = x >> 8
                o += 2
    return out
func exr_huffman(d, at, n):
    let bad = "Could not decode EXR image: Invalid/Corrupted data found when decoding pixels."
    let low = u32_at(d, at)
    let high = u32_at(d, at + 4)
    let nbits = u32_at(d, at + 12)
    let out = typed.i32(n)
    if low > 65536 or high > 65536:
        fail(bad)
    let pos = (at + 20) * 8
    let end = len(d) * 8
    func bits(k):
        let r = 0
        for i in range(k):
            r = r << 1 | (d[pos >> 3] >> (7 - (pos & 7)) & 1 if pos < end else 0)
            pos += 1
        return r
    # the lengths of the codes, then the canonical codes: for each length the lowest code and its symbols in order
    let lens = typed.u8(65537)
    let i = low
    while i <= high:
        let l = bits(6)
        if l == 63:
            i += bits(8) + 6
        elif l >= 59:
            i += l - 57
        else:
            lens[i] = l
            i += 1
    let count = [0 for _ in range(60)]
    for k in range(low, high + 1):
        count[lens[k]] += 1
    count[0] = 0
    let first = [0 for _ in range(60)]
    let start = [0 for _ in range(60)]
    let c = 0
    let total = 0
    for l in range(58, 0, -1):
        first[l] = c
        c = (c + count[l]) >> 1
    for l in range(1, 59):
        start[l] = total
        total += count[l]
    let order = typed.i32(total + 1)
    let put = [x for x in start]
    for k in range(low, high + 1):
        if lens[k] > 0:
            order[put[lens[k]]] = k
            put[lens[k]] += 1
    pos = (pos + 7) // 8 * 8
    end = min2(pos + nbits, end)
    let o = 0
    while pos < end:
        let code = 0
        let l = 0
        let sym = -1
        while sym < 0:
            if pos >= end or l >= 58:
                fail(bad)
            code = code << 1 | (d[pos >> 3] >> (7 - (pos & 7)) & 1)
            pos += 1
            l += 1
            if count[l] > 0 and code >= first[l] and code < first[l] + count[l]:
                sym = order[start[l] + code - first[l]]
        if sym == high:      # the value before, again and again
            let k = bits(8)
            if o == 0 or o + k > n:
                fail(bad)
            for j in range(k):
                out[o + j] = out[o - 1]
            o += k
        else:
            if o >= n:
                fail(bad)
            out[o] = sym
            o += 1
    if o != n:
        fail(bad)
    return out
# one step back of the transform for the two values at p and q
func exr_pair(v, p, q, small):
    let l = v[p]
    let h = v[q]
    if small:
        l = l - 65536 if l >= 32768 else l
        h = h - 65536 if h >= 32768 else h
        let a = l + (h & 1) + (h >> 1)
        v[p] = a & 65535
        v[q] = (a - h) & 65535
    else:
        let b = (l - (h >> 1)) & 65535
        v[p] = (h + b - 32768) & 65535
        v[q] = b
func exr_waves(v, base, nx, ox, ny, oy, top):
    let small = top < 16384
    let n = min2(nx, ny)
    let p = 1
    while p <= n:
        p <<= 1
    p >>= 1
    let p2 = p
    p >>= 1
    while p >= 1:
        let y = 0
        while y <= ny - p2:
            let x = 0
            while x <= nx - p2:
                let a = base + y * oy + x * ox
                exr_pair(v, a, a + p * oy, small)
                exr_pair(v, a + p * ox, a + p * ox + p * oy, small)
                exr_pair(v, a, a + p * ox, small)
                exr_pair(v, a + p * oy, a + p * oy + p * ox, small)
                x += p2
            if nx & p != 0:
                exr_pair(v, base + y * oy + x * ox, base + (y + p) * oy + x * ox, small)
            y += p2
        if ny & p != 0:
            let x = 0
            while x <= nx - p2:
                exr_pair(v, base + y * oy + x * ox, base + y * oy + (x + p) * ox, small)
                x += p2
        p2 = p
        p >>= 1
# [format, w, h, bytes] of one of these files, nil when it is another
func other_picture(b):
    if hdr_ok(b):
        let r = read_hdr(b)
        return ["rgba32f", r[0], r[1], r[2]]
    if exr_ok(b):
        return read_exr(b)
    let p = dds_plain(b)
    if p == nil and images.format(b) == nil and tga_ok(b):
        let r = read_tga(b)
        return ["rgba8", r[0], r[1], r[2]]
    return p
