
# ---- fonts ------------------------------------------------------------------
# A rasterizer gives the picture and the measures of one character at a time (GlyphData); a Font collects them in pages, places them and
# draws. How text is placed and broken follows LÖVE's Font.cpp.
export class GlyphData extends Data:
    let cp = 0
    let w = 0
    let h = 0
    let bx = 0            # from the pen to the left edge
    let by = 0            # from the base line up to the top edge
    let adv = 0
    let cover = nil       # how much of each pixel is covered (fonts with outlines), or
    let px = nil          # a canvas with the picture at (x, y)
    let x = 0
    let y = 0
    override func init(self, cp, w, h, bx, by, adv):
        self.cp = cp
        self.w = w
        self.h = h
        self.bx = bx
        self.by = by
        self.adv = adv
    override func bytes_(self):
        if self.w <= 0 or self.h <= 0:
            return typed.u8(0)
        if self.px != nil:
            let c = gfx.canvas(self.w, self.h)
            _gl.copy(c, 0, 0, 0, 0, self.px, 0, 0, self.x, self.y, self.w, self.h)
            return _gl.pixels(c, 0, 0)
        let out = typed.u8(self.w * self.h * (2 if self.getFormat() == "la8" else 4))
        if self.cover != nil:
            for i in range(self.w * self.h):
                out[i * 2] = 255
                out[i * 2 + 1] = self.cover[i]
        return out
    override func clone(self):
        let g = GlyphData(self.cp, self.w, self.h, self.bx, self.by, self.adv)
        g.cover = self.cover
        g.px = self.px
        g.x = self.x
        g.y = self.y
        g.la = self.la
        return g
    let la = false
    func getWidth(self):
        return self.w
    func getHeight(self):
        return self.h
    func getDimensions(self):
        return [self.w, self.h]
    func getGlyph(self):
        return self.cp
    func getGlyphString(self):
        return str.from_codepoint(self.cp)
    func getAdvance(self):
        return self.adv
    func getBearing(self):
        return [self.bx, self.by]
    func getBoundingBox(self):
        return [self.bx, self.h - self.by, self.w, 2 * self.by - self.h]
    func getFormat(self):
        return "la8" if self.la else "rgba8"
    override func kinds(self):
        return ["GlyphData", "Data", "Object"]

export class Rasterizer extends Base:
    let height = 0
    let advance = 0
    let ascent = 0
    let descent = 0
    let dpi = 1.0
    let outlines = false
    let kerned = false
    func has(self, cp):
        return false
    func picture(self, cp):
        return GlyphData(cp, 0, 0, 0, 0, 0)
    func kern(self, a, b):
        return 0
    func getHeight(self):
        return self.height
    func getAdvance(self):
        return self.advance
    func getAscent(self):
        return self.ascent
    func getDescent(self):
        return self.descent
    func getLineHeight(self):
        return self.height
    func getGlyphData(self, what):
        return self.picture(cp_of(what, 1, "getGlyphData"))
    func getGlyphCount(self):
        return 0
    func hasGlyphs(self, ...what):
        return has_all([self], what)
    override func kinds(self):
        return ["Rasterizer", "Object"]
func cp_of(v, i, fn):
    if type(v) == "string":
        for cp in v.codepoints():
            return cp
        fail("UTF-8 decoding error: Not enough space")
    if type(v) != "int" and type(v) != "float":
        fail(f"bad argument #{i} to '{fn}' (number expected, got {got(v)})")
    return to_int(v)
# has one of the rasterizers each of these characters?
func has_all(rs, what):
    if len(what) == 0:
        fail("bad argument #1 to 'hasGlyphs' (number expected, got no value)")
    for i in range(len(what)):
        let v = what[i]
        let any = false
        for cp in v.codepoints() if type(v) == "string" else [cp_of(v, i + 1, "hasGlyphs")]:
            any = false
            for r in rs:
                any = any or r.has(cp)
            if not any:
                return false
        if not any:
            return false
    return true

const HINTINGS = {"normal": 0, "light": 1, "mono": 2, "none": 3}
class TrueTypeRasterizer extends Rasterizer:
    let face = nil
    let sized = nil
    func init(self, bytes, size, hinting, dpi):
        let mode = HINTINGS[hinting] ?? bad_enum("TrueType font hinting mode", hinting, ["normal", "light", "mono", "none"])
        self.dpi = dpi
        let px = mth.floor(size * dpi + 0.5)
        if px <= 0:
            fail(f"Invalid TrueType font size: {px}")
        self.face = face_of(bytes)
        self.sized = self.face.sized(px, mode)
        let m = self.sized.metrics()
        self.advance = m[0]
        self.ascent = m[1]
        self.descent = m[2]
        self.height = m[3]
        self.outlines = true
        self.kerned = true
    override func has(self, cp):
        return self.face.index(cp) != 0
    override func picture(self, cp):
        let v = self.sized.glyph(self.face.index(cp))
        if v == nil:
            fail("TrueType Font glyph error: FT_Load_Glyph failed (0x14)")
        let g = GlyphData(cp, v[0], v[1], v[2], v[3], v[4])
        g.cover = v[5]
        g.la = true
        return g
    override func kern(self, a, b):
        return self.sized.kern(self.face.index(a), self.face.index(b))
    override func getLineHeight(self):
        return to_int(self.height * 1.25)
    override func getGlyphCount(self):
        return self.face.count()
let default_face = nil
func face_of(bytes):
    if bytes == nil:
        if default_face == nil:
            default_face = _ttf.open(compress.inflate(_ldata.decode(false, lovefont.DATA.join("")))[0])
        return default_face
    let f = _ttf.open(bytes)
    if type(f) == "string":
        fail("TrueType Font loading error: FT_New_Face failed: 0x2 (problem with font file?)")
    return f

# a picture whose glyphs stand side by side, separated by columns of the colour of its first pixel
class ImageRasterizer extends Rasterizer:
    let px = nil
    let sep = 0
    let extra = 0
    let count = 0
    let at = {}              # character -> [x, width]
    func init(self, px, chars, extra, dpi):
        self.px = px
        self.dpi = dpi
        self.extra = extra
        self.height = px.height()
        self.sep = px.argb(0, 0)
        self.at = {}
        self.count = 0
        let w = px.width()
        let x = 0
        let full = false
        for cp in chars.codepoints():
            self.count += 1
            if full:
                continue
            while x < w and px.argb(x, 0) == self.sep:
                x += 1
            let from_ = x
            while x < w and px.argb(x, 0) != self.sep:
                x += 1
            if from_ >= x:
                full = true
            else:
                self.at[cp] = [from_, x - from_]
    override func has(self, cp):
        return self.at[cp] != nil
    override func picture(self, cp):
        let k = self.at[cp]
        if k == nil:
            return GlyphData(cp, 0, self.height, 0, 0, 0)
        let g = GlyphData(cp, k[1], self.height, 0, 0, k[1] + self.extra)
        let c = gfx.canvas(k[1], self.height)
        _gl.copy(c, 0, 0, 0, 0, self.px, 0, 0, k[0], 0, k[1], self.height)
        for y in range(1, self.height):          # what has the separator's colour is empty
            for x in range(k[1]):
                if c.argb(x, y) == self.sep:
                    c.argb(x, y, 0)
        g.px = c
        return g
    override func getGlyphCount(self):
        return self.count

# AngelCode BMFont, text form
class BMFontRasterizer extends Rasterizer:
    let chars = {}
    let pages = {}
    let kerns = {}
    func init(self, text, folder, images, dpi):
        self.dpi = dpi
        self.chars = {}
        self.pages = {}
        self.kerns = {}
        for i in range(len(images)):
            self.pages[i] = self.page(images[i])
        let unicode = false
        for line in text.split("\n"):
            let [tag, v] = bm_line(line)
            match tag:
                case "info":
                    unicode = num_of(v, "unicode") > 0
                case "common":
                    self.height = num_of(v, "lineHeight")
                    self.ascent = num_of(v, "base")
                case "page":
                    let i = num_of(v, "id")
                    self.pages[i] ??= self.page(image_data((folder .. "/" if folder != "" else "") .. (v["file"] ?? "")))
                case "char":
                    let g = GlyphData(num_of(v, "id"), num_of(v, "width"), num_of(v, "height"), num_of(v, "xoffset"), -num_of(v, "yoffset"), num_of(v, "xadvance"))
                    g.x = num_of(v, "x")
                    g.y = num_of(v, "y")
                    self.chars[g.cp] = [g, num_of(v, "page")]
                case "kerning":
                    self.kerns[num_of(v, "first") << 21 | num_of(v, "second")] = num_of(v, "amount")
                    self.kerned = true
                case _:
                    pass
        if len(self.chars) == 0:
            fail("Invalid BMFont file (no character definitions?)")
        let guess = self.height == 0
        for cp, k in self.chars:
            let g = k[0]
            if not unicode and cp > 127:
                fail("Invalid BMFont character id (only unicode and ASCII are supported)")
            g.px = self.pages[k[1]]
            if g.px == nil:
                fail(f"Invalid BMFont character page id: {k[1]}")
            let w = g.px.width()
            let h = g.px.height()
            if g.x < 0 or g.y < 0 or g.x >= w or g.y >= h:
                fail(f"Invalid coordinates for BMFont character {cp}.")
            if g.w > 0 and g.x + g.w > w:
                fail(f"Invalid width {g.w} for BMFont character {cp}.")
            if g.h > 0 and g.y + g.h > h:
                fail(f"Invalid height {g.h} for BMFont character {cp}.")
            if guess:
                self.height = max2(self.height, g.h)
    func page(self, d):
        if d.getFormat() != "rgba8":
            fail("Only 32-bit RGBA images are supported in BMFonts.")
        return d.px
    override func has(self, cp):
        return self.chars[cp] != nil
    override func picture(self, cp):
        let k = self.chars[cp]
        return k[0] if k != nil else GlyphData(cp, 0, 0, 0, 0, 0)
    override func kern(self, a, b):
        return self.kerns[a << 21 | b] ?? 0
    override func getGlyphCount(self):
        return len(self.chars)
# tag and attributes of a line like:   char id=32 x=0 y=0 file="a b.png"
func bm_line(line):
    let v = {}
    let n = len(line)
    let tag = line[:line.find(" ")] if " " in line else line
    let at = 0
    while at < n:
        let eq = at
        while eq < n and line[eq] != 61:
            eq += 1
        if eq + 1 >= n:
            break
        let k = eq
        while k > 0 and line[k - 1] != 32:
            k -= 1
        if k == 0:
            break
        let from_ = eq + 1
        let to = from_ + 1
        if line[from_] == 34:
            from_ += 1
            to = from_
            while to < n and line[to] != 34:
                to += 1
        else:
            while to < n and line[to] != 32:
                to += 1
        v[line[k:eq]] = line[from_:to]
        at = to
    return [tag.trim(), v]
func num_of(v, k):          # as strtol reads it
    let s = (v[k] ?? "0").trim()
    let r = 0
    let neg = false
    for i in range(len(s)):
        if i == 0 and (s[0] == 45 or s[0] == 43):
            neg = s[0] == 45
        elif s[i] >= 48 and s[i] <= 57:
            r = r * 10 + s[i] - 48
        else:
            break
    return -r if neg else r

# ---- love.font ----------------------------------------------------------------
# [bytes, name] of a file name, a File or a Data
func file_of(v, fn):
    if type(v) == "string":
        return [files.bytes(v), v]
    if is_instance(v, Data):
        return [_ldata.bytes(v.bytes_()), v.getFilename() if is_instance(v, FileData) else ""]
    if is_instance(v, File):
        return [files.bytes(v.getFilename()), v.getFilename()]
    fail(f"bad argument #1 to '{fn}' (filename, File, or FileData expected)")
func is_number(v):
    return type(v) == "int" or type(v) == "float"
func at_or(a, i, other):
    return a[i] ?? other if i < len(a) else other
func f_newRasterizer(...a):
    if len(a) == 0 or a[0] == nil or is_number(a[0]) or len(a) > 1 and is_number(a[1]):
        return f_newTrueTypeRasterizer(...a)
    if at_or(a, 1, nil) != nil:
        return f_newBMFontRasterizer(...a)
    let [b, name] = file_of(a[0], "newRasterizer")
    if type(_ttf.open(b)) != "string":
        return TrueTypeRasterizer(b, 12, "normal", 1.0)
    if len(b) > 4 and _ldata.text(b, 0, 4) == "info":
        return f_newBMFontRasterizer(a[0])
    fail("Invalid font file: " .. name)
func f_newTrueTypeRasterizer(...a):
    let own = len(a) > 0 and a[0] != nil and not is_number(a[0])
    let k = 1 if own else 0
    return TrueTypeRasterizer(file_of(a[0], "newTrueTypeRasterizer")[0] if own else nil, to_int(at_or(a, k, 12)), at_or(a, k + 1, "normal"), at_or(a, k + 2, 1.0))
func f_newBMFontRasterizer(...a):
    let [b, name] = file_of(at_or(a, 0, nil), "newBMFontRasterizer")
    let pics = []
    let p = at_or(a, 1, nil)
    if p != nil:
        pics = [image_data(v) for v in _love.list(p)] if type(p) == "table" or type(p) == "array" else [image_data(p)]
    let cut = 0
    for i in range(len(name)):
        if name[i] == 47:
            cut = i
    return BMFontRasterizer(text_of(b), name[:cut], pics, at_or(a, 2, 1.0))
func f_newImageRasterizer(...a):
    let d = image_data(at_or(a, 0, nil))
    need_type(at_or(a, 1, nil), "string", 2, "newImageRasterizer")
    if d.getFormat() != "rgba8":
        fail("Only 32-bit RGBA images are supported in Image Fonts!")
    return ImageRasterizer(d.px, a[1], to_int(at_or(a, 2, 0)), at_or(a, 3, 1.0))
func f_newGlyphData(r, what = nil):
    if not is_instance(r, Rasterizer):
        fail(f"bad argument #1 to 'newGlyphData' (Rasterizer expected, got {got(r)})")
    return r.picture(cp_of(what, 2, "newGlyphData"))
export const font = {newRasterizer: f_newRasterizer, newTrueTypeRasterizer: f_newTrueTypeRasterizer, newBMFontRasterizer: f_newBMFontRasterizer,
    newImageRasterizer: f_newImageRasterizer, newGlyphData: f_newGlyphData}

# ---- Font ---------------------------------------------------------------------
# one glyph: the page (a canvas) that holds its picture, where on it, from the pen to the picture, its scale, and the advance
class Glyph:
    let page = nil
    let x = 0
    let y = 0
    let w = 0
    let h = 0
    let dx = 0.0
    let dy = 0.0
    let sx = 1.0
    let sy = 1.0
    let adv = 0

# text ready to be drawn: for every page the flat element array canvas.images takes
class Run:
    let pages = []
    let width = 0
    let height = 0
    func init(self):
        self.pages = []
    func add(self, g, x, y, r, gg, b, a):
        let e = nil
        for p in self.pages:
            if p[0] == g.page:
                e = p
        if e == nil:
            e = [g.page, [], 0]
            self.pages.append(e)
        # (all of them floats: such an array is half as large, and read faster)
        e[1].extend([0.0 + x + g.dx, 0.0 + y + g.dy, 0.0, 0.0 + g.sx, 0.0 + g.sy, 0.0, 0.0, 0.0, 0.0, 0.0 + g.x, 0.0 + g.y, 0.0 + g.w, 0.0 + g.h, 0.0 + r, 0.0 + gg, 0.0 + b, 0.0 + a])
        e[2] += 1
    func draw(self, c):
        for p in self.pages:
            c.images(p[0], p[1], p[2], nil, true)

const ALIGNS = ["left", "center", "right", "justify"]
const WHITE = [1.0, 1.0, 1.0, 1.0]
export class Font extends Base:
    let rs = []                  # the rasterizers: its own and those of the fallbacks
    let dpi = 1.0
    let height = 14
    let up = 0                   # from the top of a line to where the glyphs' own origin is
    let spacing = 1.0
    let min = "linear"
    let mag = "linear"
    let aniso = 1.0
    let glyphs = {}
    let page = nil
    let pages = []
    let px = 0
    let py = 0
    let row = 0
    let cache = {}
    let cached = 0
    let widths = {}          # of the lines getWidth was asked about
    let kerned = false
    let kerns = {}
    func init(self, r):
        self.rs = [r]
        self.dpi = r.dpi
        self.min = default_min
        self.mag = default_mag
        self.reset()
        self.height = to_int(mth.floor(r.height / self.dpi + 0.5))
        self.up = self.getBaseline() if r.outlines else 0
    func reset(self):
        self.glyphs = {}
        self.cache = {}
        self.widths = {}
        self.kerns = {}
        self.cached = 0
        self.pages = []
        self.page = nil
        self.kerned = false
        for r in self.rs:
            self.kerned = self.kerned or r.kerned
    # room for a picture of w x h pixels on the current page: the places are those of LÖVE, for which texel a pixel gets can depend on them
    func place(self, g, w, h):
        if self.page != nil and self.px + w + 2 > self.page.width():
            self.px = 2
            self.py += self.row
            self.row = 2
        if self.page == nil or self.py + h + 2 > self.page.height() or w + 4 > self.page.width():
            let tall = to_int(self.rs[0].height)
            let pw = 128
            let ph = 128
            if self.page != nil:           # the next one is larger
                pw = self.page.width()
                ph = self.page.height()
                if pw == ph and pw < 2048:
                    pw *= 2
                elif ph < pw:
                    ph *= 2
            while tall * 0.8 * tall * 30 > pw * ph and (pw < 2048 or ph < 2048) or w + 4 >= pw or h + 4 >= ph:
                if pw == ph:
                    pw *= 2
                else:
                    ph *= 2
            self.page = gfx.canvas(pw, ph)
            if self.rs[0].outlines:
                _ttf.blank(self.page)
            self.page.set_linear(self.mag == "linear")
            self.pages.append(self.page)
            self.px = 2
            self.py = 2
            self.row = 2
        g.page = self.page
        g.x = self.px
        g.y = self.py
        g.w = w
        g.h = h
        self.px += w + 2
        self.row = max2(self.row, h + 2)
    func glyph(self, cp):
        let g = self.glyphs[cp]
        if g != nil:
            return g
        g = Glyph()
        let from_ = nil
        for r in self.rs:
            if from_ == nil and r.has(cp):
                from_ = r
        if from_ == nil and cp == 9:
            g.adv = to_int(mth.floor(self.rs[0].picture(32).adv * 4 / self.dpi + 0.5))
        elif from_ == nil and cp > 32 and not lua_mode and self.rs[0].outlines and gfx.text_advance(str.from_codepoint(cp)) == 12:
            # not in LÖVE: the built-in Japanese glyphs, cells of 12 x 12
            let k = max2(1, to_int(self.height / 13))
            self.place(g, 12 * k, 12 * k)
            g.page.stamp(g.x, g.y + 3 * k, str.from_codepoint(cp), k)
            g.dy = self.up - 10 * k
            g.adv = 12 * k + k // 2
        else:
            let r = from_ ?? self.rs[0]
            let d = r.picture(cp)
            g.adv = to_int(mth.floor(d.adv / r.dpi + 0.5))
            if d.w > 0 and d.h > 0:
                self.place(g, d.w, d.h)
                if d.cover != nil:
                    _ttf.stamp(g.page, g.x, g.y, d.w, d.cover)
                elif d.px != nil:
                    _gl.copy(g.page, 0, 0, g.x, g.y, d.px, 0, 0, d.x, d.y, d.w, d.h)
                g.dx = d.bx / r.dpi
                g.dy = self.up - d.by / r.dpi
                if r.dpi != 1:           # drawn with a border of one pixel, which LÖVE does not make smaller on the left and above
                    g.sx = ((d.w + 1) / r.dpi + 1.0) / (d.w + 2)
                    g.sy = ((d.h + 1) / r.dpi + 1.0) / (d.h + 2)
                    g.dx += g.sx - 1.0
                    g.dy += g.sy - 1.0
        self.glyphs[cp] = g
        return g
    func kern(self, a, b):
        if not self.kerned:
            return 0
        let k = self.kerns[a << 21 | b]
        if k == nil:
            let from_ = self.rs[0]
            for i in range(len(self.rs)):
                let r = self.rs[len(self.rs) - 1 - i]
                if r.has(a) and r.has(b):
                    from_ = r
            k = to_int(mth.floor(from_.kern(a, b) / from_.dpi + 0.5))
            self.kerns[a << 21 | b] = k
        return k
    # places the characters cps[i:n] from (x, y) on, over several lines when there are line ends; extra: added to every space (justified text)
    func lay(self, run, cps, marks, x0, y, extra):
        let x = x0
        let prev = 0
        let widest = 0
        let col = WHITE
        let at = 0
        let nm = len(marks)
        for i in range(len(cps)):
            let cp = cps[i]
            if at < nm and marks[at][0] == i:
                col = marks[at][1]
                at += 1
            if cp == 10:
                widest = max2(widest, x)
                y += mth.floor(self.height * self.spacing + 0.5)
                x = x0
                prev = 0
                continue
            if cp == 13:
                continue
            let g = self.glyph(cp)
            if prev != 0:
                x += self.kern(prev, cp)
            if g.page != nil:
                run.add(g, x, y, col[0], col[1], col[2], col[3])
            x += g.adv
            if cp == 32 and extra != 0:
                x = mth.floor(x + extra)
            prev = cp
        run.width = to_int(max2(widest, x)) - to_int(x0)
        run.height = to_int(y) + (to_int(mth.floor(self.height * self.spacing + 0.5)) if x > 0 else 0)
    func measure(self, s):
        let x = 0
        let prev = 0
        for cp in s.codepoints():
            if cp == 13:
                continue
            x += self.glyph(cp).adv
            if prev != 0:
                x += self.kern(prev, cp)
            prev = cp
        return x
    # the lines (each [characters, colour marks, width]) that are no wider than limit, broken at spaces, inside a word only when it does not fit alone
    func broken(self, cps, marks, limit):
        let lines = []
        let width = 0
        let before = 0               # the width before the last space, and of the spaces at the end
        let after = 0
        let prev = 0
        let space = -1
        let col = WHITE
        let mark = false
        let at = -1
        let last = len(marks) - 1
        let out = []
        let cols = []
        let i = 0
        while i < len(cps):
            let c = cps[i]
            if at < last and marks[at + 1][0] == i:
                at += 1
                col = marks[at][1]
                mark = true
            if c == 10:
                lines.append([out, cols, width - after])
                mark = true
                width = 0
                before = 0
                after = 0
                prev = 0
                space = -1
                out = []
                cols = []
                i += 1
                continue
            if c == 13:
                i += 1
                continue
            let cw = self.glyph(c).adv + (self.kern(prev, c) if prev != 0 else 0)
            if c != 32 and width + cw > limit:
                if len(out) == 0:
                    i += 1
                elif space >= 0:
                    while len(out) > 0 and out[len(out) - 1] != 32:
                        out.pop()
                    while len(cols) > 0 and cols[len(cols) - 1][0] >= len(out):
                        cols.pop()
                    let k = at
                    while k >= 0:
                        if marks[k][0] <= space:
                            col = marks[k][1]
                            at = k
                            break
                        k -= 1
                    width = before
                    i = space + 1
                lines.append([out, cols, width])
                mark = true
                prev = 0
                width = 0
                before = 0
                after = 0
                out = []
                cols = []
                space = -1
                continue
            if prev != 32 and c == 32:
                before = width
            width += cw
            prev = c
            if mark:
                cols.append([len(out), col])
                mark = false
            out.append(c)
            if c == 32:
                space = i
                after += cw
            else:
                after = 0
            i += 1
        lines.append([out, cols, width - after])
        return lines
    func getWidth(self, s):
        if type(s) != "string":
            if not is_number(s):
                fail(f"bad argument #1 to 'getWidth' (string expected, got {got(s)})")
            s = to_string(s)
        let known = self.widths[s]
        if known != nil:
            return known
        let w = 0
        for line in s.split("\n") if "\n" in s else [s]:
            w = max2(w, self.measure(line))
        if len(self.widths) >= 2000:
            self.widths = {}
        self.widths[s] = w
        return w
    func getWrap(self, s, limit):
        need_text(s, "getWrap")
        need_number(limit, 2, "getWrap")
        let [cps, marks] = characters(s)
        let w = 0
        let out = []
        for l in self.broken(cps, marks, limit):
            w = max2(w, l[2])
            out.append([str.from_codepoint(cp) for cp in l[0]].join(""))
        return [w, listed(out)]
    func getHeight(self):
        return self.height
    func getAscent(self):
        return to_int(mth.floor(self.rs[0].ascent / self.dpi + 0.5))
    func getDescent(self):
        return to_int(mth.floor(self.rs[0].descent / self.dpi + 0.5))
    func getBaseline(self):
        let a = self.getAscent()
        return a if a != 0 else to_int(mth.floor(self.height / 1.25 + 0.5)) if self.rs[0].outlines else 0
    func setLineHeight(self, v):
        self.spacing = v
        self.cache = {}
        self.widths = {}
    func getLineHeight(self):
        return self.spacing
    func setFilter(self, min, mag = nil, aniso = nil):
        self.min = one_of("filter mode", min, ["none", "linear", "nearest"])
        self.mag = one_of("filter mode", mag ?? min, ["none", "linear", "nearest"])
        self.aniso = aniso ?? 1.0
        for p in self.pages:
            p.set_linear(self.mag == "linear")
    func getFilter(self):
        return [self.min, self.mag, self.aniso]
    func hasGlyphs(self, ...what):
        return has_all(self.rs, what)
    func getKerning(self, a, b):
        return self.kern(cp_of(a, 1, "getKerning"), cp_of(b, 2, "getKerning"))
    func setFallbacks(self, ...fonts):
        for f in fonts:
            if not is_instance(f, Font):
                fail(f"bad argument #1 to 'setFallbacks' (Font expected, got {got(f)})")
            if f.rs[0].outlines != self.rs[0].outlines:
                fail("Font fallbacks must be of the same font type.")
        self.rs = [self.rs[0]] + [f.rs[0] for f in fonts]
        self.reset()
    func getDPIScale(self):
        return self.dpi
    override func kinds(self):
        return ["Font", "Object"]

func max2(a, b):
    return a if a > b else b
func min2(a, b):
    return a if a < b else b
func need_text(s, fn):
    let t = type(s)
    if t != "string" and t != "int" and t != "float" and t != "table" and t != "array":
        fail(f"bad argument #1 to '{fn}' (string expected, got {got(s)})")
# the characters of a text, or of coloured text ([colour, string, colour, string, ...]) with the places where another colour begins
func characters(s):
    if type(s) == "table":
        s = _love.list(s)
    if type(s) != "array":
        return [[cp for cp in to_string(s).codepoints()], []]
    let cps = []
    let marks = []
    let col = WHITE
    for v in s:
        if type(v) == "table" or type(v) == "array":
            v = _love.list(v)
            col = [clamp1(v[0]), clamp1(v[1]), clamp1(v[2]), clamp1(v[3] if len(v) > 3 and v[3] != nil else 1.0)]
        else:
            v = to_string(v)
            if v != "":
                marks.append([len(cps), col])
                for cp in v.codepoints():
                    cps.append(cp)
    return [cps, marks]
# the laid-out form of a text; limit nil: as it is, else broken into lines and aligned. Texts in one colour are remembered
func need_number(v, i, fn):
    if type(v) != "int" and type(v) != "float":
        fail(f"bad argument #{i} to '{fn}' (number expected, got {got(v)})")
func layout(font, s, limit, align):
    let key = nil
    if type(s) != "table" and type(s) != "array":
        s = to_string(s)
        key = s if limit == nil else s .. "\u{1}" .. to_string(limit) .. "\u{1}" .. align
        let known = font.cache[key]
        if known != nil:
            return known
    let [cps, marks] = characters(s)
    let run = Run()
    if limit == nil:
        font.lay(run, cps, marks, 0, 0, 0)
    else:
        limit = max2(limit, 0)
        let y = 0.0
        let widest = 0
        for l in font.broken(cps, marks, limit):
            let w = l[2]
            let x = 0
            let extra = 0
            widest = max2(widest, w)
            if align == "right":
                x = mth.floor(limit - w)
            elif align == "center":
                x = mth.floor((limit - w) / 2.0)
            elif align == "justify" and w < limit:
                let spaces = 0
                for cp in l[0]:
                    if cp == 32:
                        spaces += 1
                extra = (limit - w) / spaces if spaces > 0 else 0
            font.lay(run, l[0], l[1], x, mth.floor(y), extra)
            y += font.height * font.spacing
        run.width = widest
        run.height = to_int(y)
    if key != nil:
        if font.cached >= 512:
            font.cache = {}
            font.cached = 0
        font.cache[key] = run
        font.cached += 1
    return run

export class Text extends Base:
    let font = nil
    let parts = []            # [run, text, limit, align, place or nil]
    func init(self, font, s):
        self.font = font
        self.parts = []
        if s != nil:
            self.set(s)
    func put(self, s, limit, align, at):
        self.parts.append([layout(self.font, s, limit, align), s, limit, align, at])
        return len(self.parts)
    func set(self, s):
        need_text(s, "set")
        self.parts = []
        if len(characters(s)[0]) > 0:
            self.put(s, nil, "left", nil)
    func setf(self, s, limit, align = nil):
        need_text(s, "setf")
        need_number(limit, 2, "setf")
        need_type(align, "string", 3, "setf")
        one_of("align mode", align, ALIGNS)
        self.parts = []
        if len(characters(s)[0]) > 0:
            self.put(s, limit, align, nil)
    func add(self, s, ...at):
        need_text(s, "add")
        return self.put(s, nil, "left", at)
    func addf(self, s, limit, align = nil, ...at):
        need_text(s, "addf")
        need_number(limit, 2, "addf")
        need_type(align, "string", 3, "addf")
        one_of("align mode", align, ALIGNS)
        return self.put(s, limit, align, at)
    func clear(self):
        self.parts = []
    func size(self, i):
        i = len(self.parts) - 1 if i == nil or i < 1 else to_int(i) - 1
        return self.parts[i][0] if i >= 0 and i < len(self.parts) else Run()
    func getWidth(self, i = nil):
        return self.size(i).width
    func getHeight(self, i = nil):
        return self.size(i).height
    func getDimensions(self, i = nil):
        return [self.getWidth(i), self.getHeight(i)]
    func getFont(self):
        return self.font
    func setFont(self, f):
        if not is_instance(f, Font):
            fail(f"bad argument #1 to 'setFont' (Font expected, got {got(f)})")
        self.font = f
        for p in self.parts:
            p[0] = layout(f, p[1], p[2], p[3])
    func paint(self, c):
        for p in self.parts:
            let a = p[4]
            if a == nil or len(a) == 0:
                p[0].draw(c)
            else:
                while len(a) < 9:
                    a.append(nil)
                text_at(p[0], a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8])
    override func kinds(self):
        return ["Text", "Drawable", "Object"]
