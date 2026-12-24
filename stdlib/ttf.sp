# ttf: TrueType fonts (glyf outlines) for gfx canvases.
#
#   import ttf
#   let face = ttf.parse(bytes)              # bytes: a typed.u8 (fs.read_bytes)
#   let g = face.glyph("A"[0])               # glyph number of a code point (0: not in the font)
#   face.advance(g)                          # in font units; face.units units are one em
#   face.draw(canvas, g, size, x, y)         # the outline, `size` pixels to the em, its origin on the baseline at (x, y), in the canvas' colour
#
# Tables read: head hhea maxp hmtx cmap (formats 0, 4, 6, 12) loca glyf kern (format 0). Hinting programs are ignored.
# Fonts with PostScript outlines (.otf with a CFF table) are refused.
import typed

const ASCII = " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~"
func chr(b):
    return "\u{20}" if b < 32 or b > 126 else ASCII[b - 32:b - 31]

func fail(msg):
    throw error("ValueError", msg)

export class Face:
    let d = nil
    let tables = {}
    let units = 1000
    let ascent = 0
    let descent = 0
    let gap = 0
    let count = 0
    let hcount = 0
    let long_loca = false
    let cmap_at = 0
    let cmap_format = 0
    let kern_at = 0
    let kern_n = 0
    func init(self, d):
        self.d = d
        self.tables = {}
        let base = 0
        if len(d) < 12:
            fail("not a font")
        if self.u32(0) == 0x74746366:      # "ttcf": a collection; its first font
            base = self.u32(12)
        let tag = self.u32(base)
        if tag == 0x4f54544f:
            fail("fonts with PostScript outlines (CFF) are not supported")
        if tag != 0x00010000 and tag != 0x74727565:
            fail("not a TrueType font")
        for i in range(self.u16(base + 4)):
            let at = base + 12 + i * 16
            let name = ""
            for k in range(4):
                name ..= chr(d[at + k])
            self.tables[name] = self.u32(at + 8)
        for name in ["head", "hhea", "maxp", "hmtx", "cmap", "loca", "glyf"]:
            if name not in self.tables:
                fail("the font has no " .. name .. " table")
        self.units = self.u16(self.tables["head"] + 18)
        if self.units == 0:
            fail("damaged font")
        self.long_loca = self.u16(self.tables["head"] + 50) != 0
        let hh = self.tables["hhea"]
        self.ascent = self.s16(hh + 4)
        self.descent = self.s16(hh + 6)
        self.gap = self.s16(hh + 8)
        self.hcount = self.u16(hh + 34)
        self.count = self.u16(self.tables["maxp"] + 4)
        self.find_cmap()
        if "kern" in self.tables:
            let k = self.tables["kern"]
            if self.u16(k) == 0 and self.u16(k + 2) > 0 and self.d[k + 8] == 0:
                self.kern_n = self.u16(k + 10)
                self.kern_at = k + 18
    func u16(self, at):
        return self.d[at] << 8 | self.d[at + 1]
    func s16(self, at):
        let v = self.d[at] << 8 | self.d[at + 1]
        return v - 65536 if v >= 32768 else v
    func u32(self, at):
        return self.u16(at) << 16 | self.u16(at + 2)
    func find_cmap(self):
        let base = self.tables["cmap"]
        let best = -1
        for i in range(self.u16(base + 2)):
            let at = base + 4 + i * 8
            let platform = self.u16(at)
            let enc = self.u16(at + 2)
            let off = base + self.u32(at + 4)
            let fmt = self.u16(off)
            if fmt not in [0, 4, 6, 12]:
                continue
            let rank = 0
            if platform == 3 and enc == 10 or platform == 0 and enc >= 4:
                rank = 4
            elif platform == 3 and enc == 1 or platform == 0:
                rank = 3
            elif platform == 3:
                rank = 2
            if rank > best:
                best = rank
                self.cmap_at = off
                self.cmap_format = fmt
        if best < 0:
            fail("the font has no usable character map")
    # the glyph of a code point, 0 when the font has none
    func glyph(self, cp):
        let c = self.cmap_at
        let f = self.cmap_format
        if f == 4:
            if cp > 0xffff:
                return 0
            let n2 = self.u16(c + 6)
            let lo = 0
            let hi = n2 // 2 - 1
            while lo < hi:
                let mid = (lo + hi) // 2
                if self.u16(c + 14 + mid * 2) < cp:
                    lo = mid + 1
                else:
                    hi = mid
            let start = self.u16(c + 16 + n2 + lo * 2)
            if cp < start or cp > self.u16(c + 14 + lo * 2):
                return 0
            let delta = self.u16(c + 16 + n2 * 2 + lo * 2)
            let ra = c + 16 + n2 * 3 + lo * 2
            let ro = self.u16(ra)
            if ro == 0:
                return cp + delta & 0xffff
            let g = self.u16(ra + ro + (cp - start) * 2)
            return 0 if g == 0 else g + delta & 0xffff
        if f == 12:
            let lo = 0
            let hi = self.u32(c + 12) - 1
            while lo <= hi:
                let mid = (lo + hi) // 2
                let at = c + 16 + mid * 12
                if cp < self.u32(at):
                    hi = mid - 1
                elif cp > self.u32(at + 4):
                    lo = mid + 1
                else:
                    return self.u32(at + 8) + cp - self.u32(at)
            return 0
        if f == 6:
            let first = self.u16(c + 6)
            return self.u16(c + 10 + (cp - first) * 2) if cp >= first and cp < first + self.u16(c + 8) else 0
        return self.d[c + 6 + cp] if cp < 256 else 0
    func advance(self, g):
        let i = g if g < self.hcount else self.hcount - 1
        return self.u16(self.tables["hmtx"] + i * 4)
    # the adjustment between two glyphs, in font units
    func kern(self, a, b):
        let lo = 0
        let hi = self.kern_n - 1
        let key = a << 16 | b
        while lo <= hi:
            let mid = (lo + hi) // 2
            let at = self.kern_at + mid * 6
            let k = self.u32(at)
            if k == key:
                return self.s16(at + 4)
            if k < key:
                lo = mid + 1
            else:
                hi = mid - 1
        return 0
    # where the glyph's outline is, or -1 for one without ink
    func offset(self, g):
        if g < 0 or g >= self.count:
            return -1
        let l = self.tables["loca"]
        let a = self.u32(l + g * 4) if self.long_loca else self.u16(l + g * 2) * 2
        let b = self.u32(l + g * 4 + 4) if self.long_loca else self.u16(l + g * 2 + 2) * 2
        return self.tables["glyf"] + a if b > a else -1
    # [xmin, ymin, xmax, ymax] in font units, y upwards; nil for a glyph without ink
    func box(self, g):
        let at = self.offset(g)
        if at < 0:
            return nil
        return [self.s16(at + 2), self.s16(at + 4), self.s16(at + 6), self.s16(at + 8)]
    func add(self, canvas, g, a, b, c, d, e, f, depth):
        let at = self.offset(g)
        if at < 0:
            return
        if self.s16(at) >= 0:
            canvas.outline(self.d, at, a, b, c, d, e, f)
            return
        if depth > 5:
            fail("damaged font: glyphs nested too deeply")
        let q = at + 10
        while true:
            let flags = self.u16(q)
            let part = self.u16(q + 2)
            q += 4
            let dx = 0
            let dy = 0
            if flags & 1 != 0:
                dx = self.s16(q)
                dy = self.s16(q + 2)
                q += 4
            else:
                dx = self.d[q] - 256 if self.d[q] >= 128 else self.d[q]
                dy = self.d[q + 1] - 256 if self.d[q + 1] >= 128 else self.d[q + 1]
                q += 2
            if flags & 2 == 0:
                dx = 0
                dy = 0
            let m = [1.0, 0.0, 0.0, 1.0]
            if flags & 8 != 0:
                m[0] = self.s16(q) / 16384
                m[3] = m[0]
                q += 2
            elif flags & 0x40 != 0:
                m[0] = self.s16(q) / 16384
                m[3] = self.s16(q + 2) / 16384
                q += 4
            elif flags & 0x80 != 0:
                for i in range(4):
                    m[i] = self.s16(q + i * 2) / 16384
                q += 8
            self.add(canvas, part, a * m[0] + c * m[1], b * m[0] + d * m[1], a * m[2] + c * m[3], b * m[2] + d * m[3], a * dx + c * dy + e, b * dx + d * dy + f, depth + 1)
            if flags & 0x20 == 0:
                break
    func draw(self, canvas, g, size, x, y, smooth = true):
        let s = size / self.units
        self.add(canvas, g, s, 0.0, 0.0, -s, x, y, 0)
        canvas.fill_path(smooth)

export func parse(d):
    return Face(d)
