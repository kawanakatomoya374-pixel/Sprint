# ---- objects ----------------------------------------------------------------

# pixels in memory: love.image.newImageData
export class ImageData:
    let px = nil
    func init(self, px):
        self.px = px
    func getWidth(self):
        return self.px.width()
    func getHeight(self):
        return self.px.height()
    func getDimensions(self):
        return [self.px.width(), self.px.height()]
    func getPixel(self, x, y):
        let v = self.px.argb(to_int(x), to_int(y))
        return [(v >> 16 & 255) / 255.0, (v >> 8 & 255) / 255.0, (v & 255) / 255.0, (v >> 24) / 255.0]
    func setPixel(self, x, y, r, g = nil, b = nil, a = 1.0):
        if g == nil:
            r = _love.list(r)
            self.px.argb(to_int(x), to_int(y), pack(r[0], r[1], r[2], r[3] if len(r) > 3 else 1.0))
        else:
            self.px.argb(to_int(x), to_int(y), pack(r, g, b, a ?? 1.0))
    # f(x, y, r, g, b, a) returns [r, g, b, a] for every pixel
    func mapPixel(self, f, x = 0, y = 0, w = nil, h = nil):
        for yy in range(y, y + (h ?? self.px.height())):
            for xx in range(x, x + (w ?? self.px.width())):
                let [r, g, b, a] = self.getPixel(xx, yy)
                self.setPixel(xx, yy, f(xx, yy, r, g, b, a))
    func paste(self, src, dx, dy, sx = 0, sy = 0, sw = nil, sh = nil):
        for y in range(sh ?? src.px.height()):
            for x in range(sw ?? src.px.width()):
                let tx = dx + x
                let ty = dy + y
                if tx >= 0 and ty >= 0 and tx < self.px.width() and ty < self.px.height():
                    self.px.argb(tx, ty, src.px.argb(sx + x, sy + y))
    func clone(self):
        return ImageData(gfx.from_rgba(self.px.rgba(), self.px.width(), self.px.height()))
    func getString(self):
        return text_of(self.px.rgba())
    func getSize(self):
        return self.px.width() * self.px.height() * 4
    func getFormat(self):
        return "rgba8"
    func encode(self, format = "png", name = nil):
        unsupported("ImageData:encode")
    func type(self):
        return "ImageData"
    func typeOf(self, n):
        return n in ["ImageData", "Data", "Object"]
    func release(self):
        return true

func unit(v):
    return 0 if v <= 0 else 255 if v >= 1 else to_int(v * 255.0 + 0.5)
func pack(r, g, b, a):
    return unit(a) << 24 | unit(r) << 16 | unit(g) << 8 | unit(b)

# an Image or a Canvas
export class Texture:
    let px = nil
    let kind = "Image"
    let w = 0
    let h = 0
    let min = "linear"
    let mag = "linear"
    let wrap = ["clamp", "clamp"]
    func init(self, px, kind):
        self.px = px
        self.kind = kind
        self.w = px.width()
        self.h = px.height()
        self.wrap = ["clamp", "clamp"]
        self.setFilter(default_min, default_mag)
    func getWidth(self):
        return self.w
    func getHeight(self):
        return self.h
    func getDimensions(self):
        return [self.w, self.h]
    func getPixelWidth(self):
        return self.w
    func getPixelHeight(self):
        return self.h
    func getPixelDimensions(self):
        return [self.w, self.h]
    func getDPIScale(self):
        return 1.0
    func setFilter(self, min, mag = nil, aniso = 1):
        self.min = min
        self.mag = mag ?? min
        if self.min not in ["linear", "nearest"] or self.mag not in ["linear", "nearest"]:
            fail("Invalid filter mode: " .. to_string(min))
        self.px.set_linear(self.mag == "linear")
    func getFilter(self):
        return [self.min, self.mag, 1]
    func setWrap(self, h, v = nil):
        self.wrap = [h, v ?? h]
    func getWrap(self):
        return self.wrap
    func newImageData(self, slice = nil, mip = nil, x = 0, y = 0, w = nil, h = nil):
        let ww = w ?? self.w
        let hh = h ?? self.h
        let d = ImageData(gfx.canvas(ww, hh))
        for yy in range(hh):
            for xx in range(ww):
                d.px.argb(xx, yy, self.px.argb(x + xx, y + yy))
        return d
    func replacePixels(self, d, slice = nil, mip = nil, x = 0, y = 0):
        ImageData(self.px).paste(d, x ?? 0, y ?? 0)
    func renderTo(self, f):
        let old = canvas_of
        g_setCanvas(self)
        f()
        g_setCanvas(old)
    func getFormat(self):
        return "rgba8"
    func getMSAA(self):
        return 0
    func getMipmapCount(self):
        return 1
    func isReadable(self):
        return true
    func type(self):
        return self.kind
    func typeOf(self, n):
        return n == self.kind or n in ["Texture", "Drawable", "Object"]
    func release(self):
        return true

export class Quad:
    let x = 0.0
    let y = 0.0
    let w = 0.0
    let h = 0.0
    let sw = 0
    let sh = 0
    func init(self, x, y, w, h, sw, sh):
        self.x = x
        self.y = y
        self.w = w
        self.h = h
        self.sw = sw
        self.sh = sh
    func getViewport(self):
        return [self.x, self.y, self.w, self.h]
    func setViewport(self, x, y, w, h, sw = nil, sh = nil):
        self.x = x
        self.y = y
        self.w = w
        self.h = h
        self.sw = sw ?? self.sw
        self.sh = sh ?? self.sh
    func getTextureDimensions(self):
        return [self.sw, self.sh]
    func type(self):
        return "Quad"
    func typeOf(self, n):
        return n in ["Quad", "Object"]
    func release(self):
        return true

# ---- fonts ------------------------------------------------------------------
# one glyph: the page (a canvas) that holds its picture, where on it, how far from the pen to the picture, and the advance
class Glyph:
    let page = nil
    let x = 0
    let y = 0
    let w = 0
    let h = 0
    let dx = 0
    let dy = 0
    let adv = 0
    let id = 0
    func init(self, id, adv):
        self.id = id
        self.adv = adv

# text ready to be drawn: for every page the flat element array canvas.images takes
class Run:
    let pages = []
    let width = 0
    func init(self):
        self.pages = []
    func add(self, g, x, y, r, gg, b, a):
        if g.page == nil:
            return
        let e = nil
        for p in self.pages:
            if p[0] == g.page:
                e = p
        if e == nil:
            e = [g.page, [], 0]
            self.pages.append(e)
        e[1].extend([x + g.dx, y + g.dy, 0, 1, 1, 0, 0, 0, 0, g.x, g.y, g.w, g.h, r, gg, b, a])
        e[2] += 1
    func draw(self, c):
        for p in self.pages:
            c.images(p[0], p[1], p[2])

export class Font:
    let face = nil
    let size = 12
    let scale = 0.0
    let height = 14
    let ascent = 12
    let descent = -3
    let baseline = 11
    let spacing = 1.0
    let min = "linear"
    let mag = "linear"
    let glyphs = {}
    let page = nil
    let px = 0
    let py = 0
    let row = 0
    let cache = {}
    let cached = 0
    let kerns = nil
    let fallbacks = []
    func init(self, face, size):
        self.face = face
        self.size = size
        self.glyphs = {}
        self.cache = {}
        self.fallbacks = []
        self.min = default_min
        self.mag = default_mag
        if face != nil:
            self.scale = size / face.units
            self.ascent = mth.ceil(face.ascent * self.scale)
            self.descent = mth.floor(face.descent * self.scale)
            self.height = to_int((face.ascent - face.descent + face.gap) * self.scale + 0.5)
            self.baseline = to_int(self.height / 1.25 + 0.5)
    # room for a picture of w x h pixels on the current page
    func place(self, g, w, h):
        let need = max2(w, h) + 2
        if self.page != nil and self.px + w + 1 > self.page.width():
            self.px = 1
            self.py += self.row + 1
            self.row = 0
        if self.page == nil or self.py + h + 1 > self.page.height() or w + 2 > self.page.width():
            let side = 128
            while side < need or side < self.size * 8 and side < 1024:
                side *= 2
            self.page = gfx.canvas(side, side)
            self.page.set_linear(self.mag == "linear")
            self.px = 1
            self.py = 1
            self.row = 0
        g.page = self.page
        g.x = self.px
        g.y = self.py
        g.w = w
        g.h = h
        self.px += w + 1
        if h > self.row:
            self.row = h
    func glyph(self, cp):
        let g = self.glyphs[cp]
        if g != nil:
            return g
        let face = self.face
        let id = face.glyph(cp) if face != nil else 0
        if id == 0 and face != nil and cp > 32:
            for f in self.fallbacks:
                if f.face != nil and f.face.glyph(cp) != 0:
                    g = f.glyph(cp)
                    self.glyphs[cp] = g
                    return g
            let ch = str.from_codepoint(cp)
            let k = max2(1, to_int((self.size + 4) / 12))
            if gfx.text_advance(ch) == 12:      # the built-in Japanese glyphs: 12 x 12 cells
                g = Glyph(0, 12 * k + max2(0, k // 2))
                self.place(g, 12 * k, 12 * k)
                g.page.stamp(g.x, g.y + 3 * k, ch, k)
                g.dy = self.baseline - 10 * k
                self.glyphs[cp] = g
                return g
        if face == nil:
            g = Glyph(0, 0)
        else:
            g = Glyph(id, to_int(face.advance(id) * self.scale + 0.5))
            let box = face.box(id)
            if box != nil and cp != 32:
                let s = self.scale
                let x0 = mth.floor(box[0] * s)
                let y0 = mth.floor(-box[3] * s)
                self.place(g, mth.ceil(box[2] * s) - x0 + 1, mth.ceil(-box[1] * s) - y0 + 1)
                face.draw(g.page, id, self.size, g.x - x0, g.y - y0)
                g.dx = x0
                g.dy = self.baseline + y0
            if cp == 9:
                g.adv = self.glyph(32).adv * 4
                g.page = nil
        self.glyphs[cp] = g
        return g
    func kern(self, a, b):
        if self.face == nil:
            return self.kerns[a.id << 21 | b.id] ?? 0 if self.kerns != nil else 0
        if self.face.kern_n == 0 or a.id == 0 or b.id == 0:
            return 0
        let k = self.face.kern(a.id, b.id)
        return 0 if k == 0 else mth.floor(k * self.scale + 0.5)
    # one line of text, its pen starting at (x, y); extra: added to every space (justified text). Returns where the pen ends
    func lay(self, run, s, x, y, extra, r, g, b, a):
        let prev = nil
        for cp in s.codepoints():
            if cp == 13:
                continue
            let gl = self.glyph(cp)
            if prev != nil:
                x += self.kern(prev, gl)
            run.add(gl, x, y, r, g, b, a)
            x += gl.adv
            if cp == 32:
                x += extra
            prev = gl
        return x
    func measure(self, s):
        let x = 0
        let prev = nil
        for cp in s.codepoints():
            if cp == 13:
                continue
            let gl = self.glyph(cp)
            if prev != nil:
                x += self.kern(prev, gl)
            x += gl.adv
            prev = gl
        return x
    # the laid-out form of a text (several lines), remembered
    func run_of(self, s):
        let run = self.cache[s]
        if run != nil:
            return run
        run = Run()
        let y = 0
        if "\n" in s:
            for line in s.split("\n"):
                run.width = max2(run.width, self.lay(run, line, 0, y, 0, 1, 1, 1, 1))
                y += to_int(self.height * self.spacing + 0.5)
        else:
            run.width = self.lay(run, s, 0, 0, 0, 1, 1, 1, 1)
        if self.cached >= 512:
            self.cache = {}
            self.cached = 0
        self.cache[s] = run
        self.cached += 1
        return run
    func getWidth(self, s):
        let w = 0
        for line in to_string(s).split("\n"):
            w = max2(w, self.measure(line))
        return w
    # lines no wider than limit, broken at spaces (inside a word only when it does not fit alone): [width, lines]
    func getWrap(self, s, limit):
        let r = self.wrap(s, limit)
        return [r[0], listed(r[1])]
    func wrap(self, s, limit):
        let out = []
        let widest = 0
        for part in to_string(plain(s)).split("\n"):
            let line = ""
            let w = 0
            for word in chunks(part):
                let ww = self.measure(word)
                let bare = word.trim_end()
                if line != "" and w + self.measure(bare) > limit:
                    out.append(line)
                    line = ""
                    w = 0
                if self.measure(bare) > limit:
                    for cp in word.codepoints():
                        let ch = str.from_codepoint(cp)
                        let cw = self.glyph(cp).adv
                        if line != "" and w + cw > limit and ch != " ":
                            out.append(line)
                            line = ""
                            w = 0
                        line ..= ch
                        w += cw
                else:
                    line ..= word
                    w += ww
            out.append(line)
        for l in out:
            widest = max2(widest, self.measure(l.trim_end()))
        return [widest, out]
    func getHeight(self):
        return self.height
    func getAscent(self):
        return self.ascent
    func getDescent(self):
        return self.descent
    func getBaseline(self):
        return self.baseline
    func setLineHeight(self, v):
        self.spacing = v
        self.cache = {}
    func getLineHeight(self):
        return self.spacing
    func setFilter(self, min, mag = nil, aniso = 1):
        self.min = min
        self.mag = mag ?? min
        for cp, g in self.glyphs:
            if g.page != nil:
                g.page.set_linear(self.mag == "linear")
    func getFilter(self):
        return [self.min, self.mag, 1]
    func hasGlyphs(self, ...what):
        for s in what:
            for cp in [s] if type(s) == "int" else s.codepoints():
                if self.face != nil and self.face.glyph(cp) == 0 and gfx.text_advance(str.from_codepoint(cp)) != 12 or self.face == nil and cp not in self.glyphs:
                    return false
        return true
    func getKerning(self, a, b):
        return self.kern(self.glyph(a if type(a) == "int" else first_cp(a)), self.glyph(b if type(b) == "int" else first_cp(b)))
    func setFallbacks(self, ...fonts):
        self.fallbacks = fonts
        self.glyphs = {}
        self.cache = {}
    func getDPIScale(self):
        return 1.0
    func type(self):
        return "Font"
    func typeOf(self, n):
        return n in ["Font", "Object"]
    func release(self):
        return true

func first_cp(s):
    for cp in s.codepoints():
        return cp
    return 32
func max2(a, b):
    return a if a > b else b
func min2(a, b):
    return a if a < b else b
# a word with the spaces that follow it, again and again
func chunks(s):
    let out = []
    let at = 0
    let n = len(s)
    let i = 0
    while i < n:
        while i < n and s[i] != 32:
            i += 1
        while i < n and s[i] == 32:
            i += 1
        out.append(s[at:i])
        at = i
    return out
# the characters of coloured text ([colour, string, colour, string, ...])
func plain(s):
    if type(s) == "table":
        s = _love.list(s)
    if type(s) != "array":
        return to_string(s)
    let out = ""
    for v in s:
        if type(v) != "array":
            out ..= to_string(v)
    return out

let default_face = nil
func builtin_face():
    if default_face == nil:
        default_face = ttf.parse(unbase64(lovefont.DATA))
    return default_face
func unbase64(rows):
    let n = 0
    for r in rows:
        n += len(r)
    let out = typed.u8(n // 4 * 3)
    let k = 0
    let bits = 0
    let have = 0
    for r in rows:
        for i in range(len(r)):
            let c = r[i]
            let v = -1
            if c >= 65 and c <= 90:
                v = c - 65
            elif c >= 97 and c <= 122:
                v = c - 71
            elif c >= 48 and c <= 57:
                v = c + 4
            elif c == 43 or c == 45:
                v = 62
            elif c == 47 or c == 95:
                v = 63
            if v < 0:
                continue
            bits = bits << 6 | v
            have += 6
            if have >= 8:
                have -= 8
                out[k] = bits >> have
                bits = bits & (1 << have) - 1
                k += 1
    return out.slice(0, k)

# a picture whose glyphs stand side by side, separated by columns of the colour of its first pixel
func image_font(px, chars, extra):
    let f = Font(nil, px.height())
    f.height = px.height()
    f.baseline = 0
    f.ascent = px.height()
    f.descent = 0
    px.set_linear(f.mag == "linear")
    let sep = px.argb(0, 0)
    let x = 0
    let w = px.width()
    for cp in chars.codepoints():
        while x < w and px.argb(x, 0) == sep:
            x += 1
        let at = x
        while x < w and px.argb(x, 0) != sep:
            x += 1
        if at >= w:
            break
        let g = Glyph(cp, x - at + extra)
        g.page = px
        g.x = at
        g.w = x - at
        g.h = px.height()
        f.glyphs[cp] = g
    return f

# AngelCode BMFont, text form
func bitmap_font(text, page_of):
    let f = Font(nil, 12)
    let pages = {}
    f.kerns = {}
    f.baseline = 0
    for line in text.split_lines():
        let v = {}
        let words = line.trim().split(" ")
        for w in words:
            let at = w.find("=")
            if at > 0:
                v[w[:at]] = w[at + 1:]
        let num = k => parse_int(v[k] ?? "0")
        match words[0]:
            case "common":
                f.height = num("lineHeight")
                f.ascent = num("base")
                f.size = f.height
            case "page":
                let px = page_of(v["file"].replace("\"", ""))
                px.set_linear(f.mag == "linear")
                pages[num("id")] = px
            case "char":
                let g = Glyph(num("id"), num("xadvance"))
                g.page = pages[num("page")] if num("width") > 0 else nil
                g.x = num("x")
                g.y = num("y")
                g.w = num("width")
                g.h = num("height")
                g.dx = num("xoffset")
                g.dy = num("yoffset")
                f.glyphs[g.id] = g
            case "kerning":
                f.kerns[num("first") << 21 | num("second")] = num("amount")
            case _:
                pass
    return f
func parse_int(s):
    let v = 0
    let neg = false
    for i in range(len(s)):
        if s[i] == 45:
            neg = true
        elif s[i] >= 48 and s[i] <= 57:
            v = v * 10 + s[i] - 48
        elif s[i] == 46:
            break
    return -v if neg else v
