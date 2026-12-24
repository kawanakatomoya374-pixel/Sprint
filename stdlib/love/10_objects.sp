# ---- objects ----------------------------------------------------------------

const COLOR_FORMATS = ["r8", "rg8", "rgba8", "srgba8", "r16", "rg16", "rgba16", "r16f", "rg16f", "rgba16f", "r32f", "rg32f", "rgba32f", "la8", "rgba4", "rgb5a1", "rgb565", "rgb10a2", "rg11b10f"]
const DATA_FORMATS = ["r8", "rg8", "rgba8", "r16", "rg16", "rgba16", "r16f", "rg16f", "rgba16f", "r32f", "rg32f", "rgba32f", "rgba4", "rgb5a1", "rgb565", "rgb10a2", "rg11b10f"]
const DEPTH_FORMATS = ["stencil8", "depth16", "depth24", "depth32f", "depth24stencil8", "depth32fstencil8"]
func pixel_store(fmt, w, h):
    return gfx.canvas(w, h) if fmt == "rgba8" else _gl.tex(0, fmt, w, h, 1, 1)

# pixels in memory: love.image.newImageData
export class ImageData extends Base:
    let px = nil         # a gfx canvas, or for other formats than rgba8 a texture of _gl
    let fmt = "rgba8"
    let plain = true
    func init(self, px, fmt = "rgba8"):
        self.px = px
        self.fmt = fmt
        self.plain = fmt == "rgba8"
    func getWidth(self):
        return self.px.width()
    func getHeight(self):
        return self.px.height()
    func getDimensions(self):
        return [self.px.width(), self.px.height()]
    func spot(self, x, y):
        if x < 0 or y < 0 or x >= self.px.width() or y >= self.px.height():
            fail("Attempt to get out-of-range pixel!")
    func getPixel(self, x, y):
        self.spot(x, y)
        if not self.plain:
            return self.px.get(to_int(x), to_int(y))
        let v = self.px.argb(to_int(x), to_int(y))
        return [(v >> 16 & 255) / 255.0, (v >> 8 & 255) / 255.0, (v & 255) / 255.0, (v >> 24) / 255.0]
    func setPixel(self, x, y, r, g = nil, b = nil, a = 1.0):
        if x < 0 or y < 0 or x >= self.px.width() or y >= self.px.height():
            fail("Attempt to set out-of-range pixel!")
        if type(r) != "int" and type(r) != "float":
            r = _love.list(r)
            a = r[3] if len(r) > 3 else 1.0
            b = r[2] if len(r) > 2 else 0.0
            g = r[1] if len(r) > 1 else 0.0
            r = r[0]
        if self.plain:
            self.px.argb(to_int(x), to_int(y), pack(r, g ?? 0.0, b ?? 0.0, a ?? 1.0))
        else:
            self.px.set(to_int(x), to_int(y), r, g ?? 0.0, b ?? 0.0, a ?? 1.0)
    # f(x, y, r, g, b, a) returns [r, g, b, a] for every pixel
    func mapPixel(self, f, x = 0, y = 0, w = nil, h = nil):
        for yy in range(y, y + (h ?? self.px.height())):
            for xx in range(x, x + (w ?? self.px.width())):
                let [r, g, b, a] = self.getPixel(xx, yy)
                let v = f(xx, yy, r, g, b, a)
                if type(v) != "array":
                    v = [v]
                self.setPixel(xx, yy, v[0], v[1] if len(v) > 1 else 0.0, v[2] if len(v) > 2 else 0.0, v[3] if len(v) > 3 else 1.0)
    func paste(self, src, dx, dy, sx = 0, sy = 0, sw = nil, sh = nil):
        _gl.copy(self.px, 0, 0, to_int(dx), to_int(dy), src.px, 0, 0, to_int(sx ?? 0), to_int(sy ?? 0), to_int(sw ?? src.px.width()), to_int(sh ?? src.px.height()))
    func clone(self):
        let d = ImageData(pixel_store(self.fmt, self.px.width(), self.px.height()), self.fmt)
        d.paste(self, 0, 0)
        return d
    func bytes_(self):
        return _gl.pixels(self.px, 0, 0)
    func getString(self):
        return _ldata.text(self.bytes_()) if lua_mode else text_of(self.bytes_())
    func getSize(self):
        return len(self.bytes_())
    func getFormat(self):
        return self.fmt
    func getPointer(self):
        return self
    func getFFIPointer(self):
        return nil
    func encode(self, format = "png", name = nil):
        one_of("encoded image format", format, ["tga", "png"])
        let w = self.px.width()
        let h = self.px.height()
        let d = nil
        if format == "png":
            let deep = self.fmt in ["rgba16", "rgba16f", "rgba32f", "r16", "rg16"]
            d = png_file(_gl.pixels(self.px, 0, 0, "rgba16" if deep else "rgba8"), w, h, deep)
        else:
            d = tga_file(_gl.pixels(self.px, 0, 0, "rgba8"), w, h)
        let f = FileData(d, name ?? f"Image.{format}")
        if name != nil:
            files.write(name, f)
        return f
    override func kinds(self):
        return ["ImageData", "Data", "Object"]

func png_part(name, body):
    let b = _gl.join([name, body])
    let n = len(body)
    let c = compress.crc32(b)
    return [typed.u8([n >> 24, n >> 16 & 255, n >> 8 & 255, n & 255]), b, typed.u8([c >> 24 & 255, c >> 16 & 255, c >> 8 & 255, c & 255])]
func png_file(p, w, h, deep):
    let head = typed.u8([w >> 24, w >> 16 & 255, w >> 8 & 255, w & 255, h >> 24, h >> 16 & 255, h >> 8 & 255, h & 255, 16 if deep else 8, 6, 0, 0, 0])
    return _gl.join([typed.u8([137, 80, 78, 71, 13, 10, 26, 10])] + png_part("IHDR", head) + png_part("IDAT", archive.zlib_pack(_gl.png_rows(p, w * (8 if deep else 4), deep))) + png_part("IEND", ""))
func tga_file(p, w, h):
    let out = typed.u8(18 + w * h * 4)
    let head = [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, w & 255, w >> 8, h & 255, h >> 8, 32, 0x20]
    for i in range(18):
        out[i] = head[i]
    for i in range(w * h):
        let k = 18 + i * 4
        out[k] = p[i * 4 + 2]
        out[k + 1] = p[i * 4 + 1]
        out[k + 2] = p[i * 4]
        out[k + 3] = p[i * 4 + 3]
    return out

func unit(v):
    return 0 if v <= 0 else 255 if v >= 1 else to_int(v * 255.0 + 0.5)
func pack(r, g, b, a):
    return unit(a) << 24 | unit(r) << 16 | unit(g) << 8 | unit(b)

const COMPARES = ["less", "lequal", "equal", "gequal", "greater", "notequal", "always", "never"]
const WRAPS = ["clamp", "clampzero", "repeat", "mirroredrepeat"]
const WRAP_NO = {"clamp": 0, "repeat": 1, "mirroredrepeat": 2, "clampzero": 3}
const DIMS = ["2d", "volume", "array", "cube"]
const DIM_NO = {"2d": 0, "array": 1, "cube": 2, "volume": 3}
func option(t, k, other = nil):
    return t[k] ?? other if t != nil else other
func need_type(v, what, i, fn):
    if v == nil or type(v) != what:
        fail(f"bad argument #{i} to '{fn}' ({what} expected, got {got(v)})")

# an Image or a Canvas
export class Texture extends Base:
    let px = nil                # a gfx canvas, or a texture of _gl for everything but a 2d rgba8 picture without mipmaps
    let kind = "Image"
    let w = 0                   # in units of the program; pw, ph: in pixels
    let h = 0
    let pw = 0
    let ph = 0
    let layers = 1
    let depth = 1
    let mips = 1
    let mipmode = "none"        # none; Canvas: manual, auto; Image: generated, data
    let fmt = "rgba8"
    let dim = "2d"
    let readable = true
    let min = "linear"
    let mag = "linear"
    let mip = nil
    let sharp = 0.0
    let aniso = 1.0
    let wrap = ["clamp", "clamp", "clamp"]
    let cmp = nil
    let fancy = false           # cannot be drawn by a plain canvas
    let samples = 0
    func init(self, px, kind, dim = "2d", fmt = "rgba8", scale = 1.0, depth = 1, mipmode = "none"):
        self.px = px
        self.kind = kind
        self.pw = px.width()
        self.ph = px.height()
        self.w = to_int(self.pw / scale + 0.5) if scale != 1.0 else self.pw
        self.h = to_int(self.ph / scale + 0.5) if scale != 1.0 else self.ph
        self.fmt = fmt
        self.dim = dim
        self.layers = depth if dim == "array" else 1
        self.depth = depth if dim == "volume" else 1
        self.mips = px.levels() if self.px_is_tex() else 1
        self.mipmode = mipmode
        self.wrap = ["clamp", "clamp", "clamp"]
        self.min = default_min
        self.mag = default_mag
        if self.mips > 1:
            self.mip = default_mip
            self.sharp = default_sharp
        self.sample()
    func px_is_tex(self):
        return _gl.is_tex(self.px)
    func sample(self):
        let w = self.wrap
        self.px.set_sampler(0 if self.min == "linear" else 1, 0 if self.mag == "linear" else 1, 0 if self.mip == nil else 1 if self.mip == "nearest" else 2,
            WRAP_NO[w[0]], WRAP_NO[w[1]], WRAP_NO[w[2]], 0 if self.cmp == nil else COMPARES.index_of(self.cmp) + 1, -self.sharp)
        self.fancy = self.px_is_tex() or self.min != self.mag or w[0] != "clamp" or w[1] != "clamp" or self.w != self.pw or self.h != self.ph
    func level(self, m):
        if m == nil:
            return 0
        if m < 1 or m > self.mips:
            fail(f"Invalid mipmap level: {m}")
        return m - 1
    func getTextureType(self):
        return self.dim
    func getWidth(self, m = nil):
        return max2(self.w >> self.level(m), 1)
    func getHeight(self, m = nil):
        return max2(self.h >> self.level(m), 1)
    func getDimensions(self, m = nil):
        return [self.getWidth(m), self.getHeight(m)]
    func getDepth(self, m = nil):
        return max2(self.depth >> self.level(m), 1)
    func getLayerCount(self):
        return self.layers
    func getPixelWidth(self, m = nil):
        return max2(self.pw >> self.level(m), 1)
    func getPixelHeight(self, m = nil):
        return max2(self.ph >> self.level(m), 1)
    func getPixelDimensions(self, m = nil):
        return [self.getPixelWidth(m), self.getPixelHeight(m)]
    func getDPIScale(self):
        return self.ph / to_float(self.h)
    func setFilter(self, min, mag = nil, aniso = 1):
        self.min = one_of("filter mode", min, ["none", "linear", "nearest"])
        self.mag = one_of("filter mode", mag ?? min, ["none", "linear", "nearest"])
        if self.min == "none" or self.mag == "none":
            fail("Invalid texture filter.")
        self.aniso = aniso ?? 1
        self.sample()
    func getFilter(self):
        return [self.min, self.mag, self.aniso]
    func setMipmapFilter(self, mode = nil, sharpness = 0.0):
        if mode != nil:
            one_of("filter mode", mode, ["none", "linear", "nearest"])
            if mode != "none" and self.mips == 1:
                fail("Non-mipmapped texture cannot have mipmap filtering.")
        self.mip = nil if mode == "none" else mode
        self.sharp = sharpness ?? 0.0
        self.sample()
    func getMipmapFilter(self):
        return [self.mip ?? "none", self.sharp]
    func setWrap(self, h, v = nil, d = nil):
        self.wrap = [one_of("wrap mode", h, WRAPS), one_of("wrap mode", v ?? h, WRAPS), one_of("wrap mode", d ?? h, WRAPS)]
        self.sample()
        return true
    func getWrap(self):
        return self.wrap
    func setDepthSampleMode(self, m = nil):
        if m != nil:
            one_of("compare mode", m, COMPARES)
            if not self.readable or self.fmt not in DEPTH_FORMATS:
                fail("Only readable depth textures can have a depth sample compare mode.")
        self.cmp = m
        self.sample()
    func getDepthSampleMode(self):
        return self.cmp
    func slice_ok(self, s):
        return s >= 0 and s < (6 if self.dim == "cube" else self.depth if self.dim == "volume" else self.layers)
    func newImageData(self, slice = nil, mip = nil, x = nil, y = nil, w = nil, h = nil):
        if self.kind != "Canvas":
            fail("newImageData is a function of Canvases")
        if not self.readable:
            fail("Canvas:newImageData cannot be called on non-readable Canvases.")
        if self.fmt in DEPTH_FORMATS:
            fail("Canvas:newImageData cannot be called on Canvases with depth/stencil pixel formats.")
        let z = slice - 1 if self.dim != "2d" else 0
        let m = (mip ?? 1) - 1
        let ww = w ?? self.pw
        let hh = h ?? self.ph
        x ??= 0
        y ??= 0
        if m < 0 or m >= self.mips or x < 0 or y < 0 or ww <= 0 or hh <= 0 or x + ww > max2(self.pw >> m, 1) or y + hh > max2(self.ph >> m, 1):
            fail("Invalid rectangle dimensions.")
        if not self.slice_ok(z):
            fail("Invalid slice index.")
        if is_active(self, nil):
            fail("Canvas:newImageData cannot be called while that Canvas is currently active.")
        let f = "rgba8" if self.fmt == "srgba8" else self.fmt
        if f not in DATA_FORMATS:
            fail(f"ImageData with the '{f}' pixel format is not supported.")
        let d = ImageData(pixel_store(f, ww, hh), f)
        _gl.copy(d.px, 0, 0, 0, 0, self.px, z, m, x, y, ww, hh)
        return d
    func replacePixels(self, d, slice = nil, mip = nil, x = nil, y = nil, reload = true):
        let z = slice - 1 if self.dim != "2d" else 0
        let m = (mip ?? 1) - 1
        let compressed = is_instance(d, CompressedImageData)
        if self.is_compressed != compressed or not compressed and d.fmt != self.fmt and not (self.fmt == "srgba8" and d.fmt == "rgba8"):
            fail("Pixel formats must match.")
        if m < 0 or self.mipmode != "data" and m > 0 or m >= self.mips:
            fail(f"Invalid image mipmap index {m + 1}.")
        if not self.slice_ok(z):
            fail(f"Invalid image slice index {z + 1}.")
        x = to_int(x ?? 0)
        y = to_int(y ?? 0)
        let [w, h] = d.getDimensions()
        let mw = max2(self.pw >> m, 1)
        let mh = max2(self.ph >> m, 1)
        if x < 0 or y < 0 or w <= 0 or h <= 0 or x + w > mw or y + h > mh:
            fail(f"Invalid rectangle dimensions (x={x}, y={y}, w={w}, h={h}) for {mw}x{mh} Image.")
        _gl.copy(self.px, z, m, x, y, d.px if not compressed else d.levels[0], 0, 0, 0, 0, w, h)
        if self.mipmode == "generated" and m == 0 and (reload ?? true):
            self.px.mipmaps()
    func generateMipmaps(self):
        if self.mips == 1 or self.mipmode == "none":
            fail("generateMipmaps can only be called on a Canvas which was created with mipmaps enabled.")
        if self.fmt in DEPTH_FORMATS:
            fail("generateMipmaps cannot be called on a depth/stencil Canvas.")
        self.px.mipmaps()
    func getMipmapMode(self):
        return self.mipmode
    let is_compressed = false
    let given_format = nil
    func isCompressed(self):
        return self.is_compressed
    func isFormatLinear(self):
        return false
    func renderTo(self, a, ...more):
        let old = [rts, rts_ds, rts_flags]
        let f = a
        let spec = self
        if self.dim != "2d":
            spec = [[self, a, 1]]
            f = more[0]
            more = more[1:]
        set_targets([[self, a - 1 if self.dim != "2d" else 0, 0]], nil, 0)
        defer set_targets(old[0], old[1], old[2])
        f(...more)
    func getFormat(self):
        return self.given_format ?? self.fmt
    func getMSAA(self):
        return self.samples
    func getMipmapCount(self):
        return self.mips
    func isReadable(self):
        return self.readable
    override func kinds(self):
        return [self.kind, "Texture", "Drawable", "Object"]


export class Quad extends Base:
    let x = 0.0
    let y = 0.0
    let w = 0.0
    let h = 0.0
    let sw = 0
    let sh = 0
    let layer = 0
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
    func setLayer(self, i):
        self.layer = to_int(i) - 1
    func getLayer(self):
        return self.layer + 1
    override func kinds(self):
        return ["Quad", "Object"]
