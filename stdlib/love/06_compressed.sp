# ---- compressed textures: read from DDS, KTX, PKM, PVR and ASTC files; a level is decoded when it is drawn ----------
const DATA_FORMATS = ["r8", "rg8", "rgba8", "r16", "rg16", "rgba16", "r16f", "rg16f", "rgba16f", "r32f", "rg32f", "rgba32f", "rgba4", "rgb5a1", "rgb565", "rgb10a2", "rg11b10f"]
const COMPRESSED_FORMATS = ["DXT1", "DXT3", "DXT5", "BC4", "BC4s", "BC5", "BC5s", "BC6h", "BC6hs", "BC7", "ETC1", "ETC2rgb", "ETC2rgba", "ETC2rgba1", "EACr", "EACrs", "EACrg", "EACrgs", "ASTC4x4", "ASTC5x4", "ASTC5x5",
    "ASTC6x5", "ASTC6x6", "ASTC8x5", "ASTC8x6", "ASTC8x8", "ASTC10x5", "ASTC10x6", "ASTC10x8", "ASTC10x10", "ASTC12x10", "ASTC12x12", "PVR1rgb2", "PVR1rgb4", "PVR1rgba2", "PVR1rgba4"]
const UNREADABLE_FORMATS = ["PVR1rgb2", "PVR1rgb4", "PVR1rgba2", "PVR1rgba4"]
func u32_at(b, i, big = false):
    return b[i + 3] | b[i + 2] << 8 | b[i + 1] << 16 | b[i] << 24 if big else b[i] | b[i + 1] << 8 | b[i + 2] << 16 | b[i + 3] << 24
func has_bytes(b, at, want):
    if len(b) < at + len(want):
        return false
    for i in range(len(want)):
        if b[at + i] != want[i]:
            return false
    return true
const FOURCC = {"DXT1": 71, "DXT3": 74, "DXT5": 77, "DXT2": 74, "DXT4": 77, "ATI1": 80, "BC4U": 80, "BC4S": 81, "ATI2": 83, "BC5U": 83, "BC5S": 84}
# the DXGI format of a DDS file, 0 when it is none that LÖVE knows
func dds_format(b):
    if len(b) < 128 or not has_bytes(b, 0, [68, 68, 83, 32]) or u32_at(b, 4) != 124 or u32_at(b, 76) != 32:
        return 0
    let flags = u32_at(b, 80)
    let bits = u32_at(b, 88)
    let [r, g, bl, a] = [u32_at(b, 92 + 4 * i) for i in range(4)]
    if flags & 0x40 != 0:
        if bits == 32:
            for m in [[0xff, 0xff00, 0xff0000, 0xff000000, 28], [0xff0000, 0xff00, 0xff, 0xff000000, 87], [0x3ff00000, 0xffc00, 0x3ff, 0xc0000000, 24], [0xffff, 0xffff0000, 0, 0, 35], [0xffffffff, 0, 0, 0, 41]]:
                if r == m[0] and g == m[1] and bl == m[2] and a == m[3]:
                    return m[4]
        if bits == 16:
            if r == 0x7c00 and g == 0x3e0 and bl == 0x1f and a == 0x8000:
                return 86
            if r == 0xf800 and g == 0x7e0 and bl == 0x1f and a == 0:
                return 85
        return 0
    if flags & 0x20000 != 0:
        if g != 0 or bl != 0:
            return 0
        if r == 0xff and a == 0xff00 and (bits == 8 or bits == 16):
            return 49
        return 61 if bits == 8 and r == 0xff and a == 0 else 56 if bits == 16 and r == 0xffff and a == 0 else 0
    if flags & 2 != 0:
        return 65 if bits == 8 else 0
    if flags & 4 != 0:
        let code = u32_at(b, 84)
        if has_bytes(b, 84, [68, 88, 49, 48]):
            return u32_at(b, 128) if len(b) >= 148 else 0
        let known = {36: 11, 111: 54, 112: 34, 113: 10, 114: 41, 115: 16, 116: 2}
        if code in known:
            return known[code]
        for name, f in FOURCC:
            if has_bytes(b, 84, [name[0], name[1], name[2], name[3]]):
                return f
    return 0
const DXGI = {70: "DXT1", 71: "DXT1", 72: "DXT1", 73: "DXT3", 74: "DXT3", 75: "DXT3", 76: "DXT5", 77: "DXT5", 78: "DXT5", 79: "BC4", 80: "BC4", 81: "BC4s", 82: "BC5", 83: "BC5", 84: "BC5s", 94: "BC6h",
    95: "BC6h", 96: "BC6hs", 97: "BC7", 98: "BC7", 99: "BC7"}
const DXGI_PLAIN = {1: "rgba32f", 2: "rgba32f", 9: "rgba16f", 10: "rgba16f", 11: "rgba16", 15: "rg32f", 16: "rg32f", 23: "rgb10a2", 24: "rgb10a2", 26: "rg11b10f", 27: "rgba8", 28: "rgba8", 29: "rgba8", 33: "rg16f",
    34: "rg16f", 35: "rg16", 39: "r32f", 41: "r32f", 48: "rg8", 49: "rg8", 53: "r16f", 54: "r16f", 56: "r16", 60: "r8", 61: "r8", 65: "r8", 85: "rgb565", 86: "rgb5a1", 87: "rgba8", 90: "rgba8", 91: "rgba8"}
const PLAIN_SIZE = {"rgba32f": 16, "rgba16f": 8, "rgba16": 8, "rg32f": 8, "rgba8": 4, "rgb10a2": 4, "rg11b10f": 4, "rg16f": 4, "rg16": 4, "r32f": 4, "rg8": 2, "r16f": 2, "r16": 2, "rgb565": 2, "rgb5a1": 2, "r8": 1}
func dds_start(b):
    return 148 if has_bytes(b, 84, [68, 88, 49, 48]) and u32_at(b, 80) & 4 != 0 else 128
# a DDS file of plain pixels: [format, w, h, bytes], nil when it is none
func dds_plain(b):
    let f = dds_format(b)
    if f not in DXGI_PLAIN or DXGI_PLAIN[f] not in DATA_FORMATS:
        return nil
    let fmt = DXGI_PLAIN[f]
    let w = u32_at(b, 16)
    let h = u32_at(b, 12)
    let start = dds_start(b)
    let n = w * h * PLAIN_SIZE[fmt]
    if n == 0 or start + n > len(b):
        fail("Could not parse DDS pixel data: No readable texture data.")
    let px = b.slice(start, start + n)
    if f in [87, 90, 91]:
        for i in range(0, n, 4):
            let v = px[i]
            px[i] = px[i + 2]
            px[i + 2] = v
    return [fmt, w, h, px]
func block_size(f):
    if f.starts_with("ASTC"):
        let [w, h] = f[4:].split("x")
        return [to_int(w), to_int(h), 16]
    return [4, 4, 8 if f in ["DXT1", "BC4", "BC4s", "ETC1", "ETC2rgb", "ETC2rgba1", "EACr", "EACrs"] else 16]
func blocks_bytes(f, w, h):
    let [bw, bh, n] = block_size(f)
    return (w + bw - 1) // bw * ((h + bh - 1) // bh) * n
const ASTC_SIZES = ["4x4", "5x4", "5x5", "6x5", "6x6", "8x5", "8x6", "8x8", "10x5", "10x6", "10x8", "10x10", "12x10", "12x12"]
const KTX_FORMATS = {0x8D64: "ETC1", 0x9270: "EACr", 0x9271: "EACrs", 0x9272: "EACrg", 0x9273: "EACrgs", 0x9274: "ETC2rgb", 0x9275: "ETC2rgb", 0x9276: "ETC2rgba1", 0x9277: "ETC2rgba1", 0x9278: "ETC2rgba",
    0x9279: "ETC2rgba", 0x8C00: "PVR1rgb4", 0x8C01: "PVR1rgb2", 0x8C02: "PVR1rgba4", 0x8C03: "PVR1rgba2", 0x83F0: "DXT1", 0x83F2: "DXT3", 0x83F3: "DXT5", 0x8C4C: "DXT1", 0x8C4E: "DXT3", 0x8C4F: "DXT5",
    0x8DBB: "BC4", 0x8DBC: "BC4s", 0x8DBD: "BC5", 0x8DBE: "BC5s", 0x8E8C: "BC7", 0x8E8D: "BC7", 0x8E8E: "BC6hs", 0x8E8F: "BC6h"}
const PVR_FORMATS = {0: "PVR1rgb2", 1: "PVR1rgba2", 2: "PVR1rgb4", 3: "PVR1rgba4", 6: "ETC1", 7: "DXT1", 9: "DXT3", 11: "DXT5", 12: "BC4", 13: "BC5", 14: "BC6h", 15: "BC7", 22: "ETC2rgb", 23: "ETC2rgba",
    24: "ETC2rgba1", 25: "EACr", 26: "EACrg"}
const KTX_START = [0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A]
# what file it is, in the order LÖVE asks
func compressed_kind(b):
    let f = dds_format(b)
    if f in DXGI:
        return "dds"
    if len(b) >= 52 and (has_bytes(b, 0, [0x50, 0x56, 0x52, 3]) or has_bytes(b, 0, [3, 0x52, 0x56, 0x50]) or has_bytes(b, 44, [0x50, 0x56, 0x52, 0x21]) or has_bytes(b, 44, [0x21, 0x52, 0x56, 0x50])):
        return "pvr"
    if len(b) >= 64 and has_bytes(b, 0, KTX_START) and (u32_at(b, 12) == 0x04030201 or u32_at(b, 12) == 0x01020304):
        return "ktx"
    if len(b) > 16 and has_bytes(b, 0, [80, 75, 77, 32]) and b[4] in [49, 50] and b[5] == 48:
        return "pkm"
    if len(b) > 16 and has_bytes(b, 0, [0x13, 0xAB, 0xA1, 0x5C]):
        return "astc"
    return nil
func is_compressed_file(b):
    return compressed_kind(b) != nil
# each reader gives [format, levels as [w, h, where in the bytes, size], bytes]
func read_dds(b):
    let f = DXGI[dds_format(b)]
    let w = u32_at(b, 16)
    let h = u32_at(b, 12)
    let start = dds_start(b)
    let at = 0
    let mips = []
    for i in range(max2(u32_at(b, 28), 1)):
        let n = blocks_bytes(f, w, h)
        if n == 0 or start + at + n > len(b):
            fail("Could not parse compressed data: No readable texture data.")
        mips.append([w, h, at, n])
        at += n
        w = max2(w // 2, 1)
        h = max2(h // 2, 1)
    return [f, mips, b.slice(start, start + at)]
func read_ktx(b):
    let big = u32_at(b, 12) == 0x01020304
    let u = i => u32_at(b, i, big)
    let code = u(28)
    let astc = code - 0x93B0 if code < 0x93D0 else code - 0x93D0
    let f = "ASTC" .. ASTC_SIZES[astc] if astc >= 0 and astc < 14 else KTX_FORMATS[code] if code in KTX_FORMATS else nil
    if f == nil:
        fail("Unsupported image format in KTX file.")
    if u(48) > 0:
        fail("Texture arrays in KTX files are not supported.")
    if u(44) > 1:
        fail("3D textures in KTX files are not supported.")
    if u(52) > 1:
        fail("Cubemap textures in KTX files are not supported.")
    let at = 64 + u(60)
    let to = 0
    let mips = []
    let parts = []
    for i in range(max2(u(56), 1)):
        if at + 4 > len(b):
            fail("Could not parse KTX file: unexpected EOF.")
        let n = u(at)
        let whole = (n + 3) // 4 * 4
        at += 4
        if at + n > len(b):
            fail("Could not parse KTX file: unexpected EOF.")
        mips.append([max2(u(36) >> i, 1), max2(u(40) >> i, 1), to, n])
        parts.append([at, n, to])
        at += whole
        to += whole
    let all = typed.u8(to)
    for p in parts:
        for i in range(p[1]):
            all[p[2] + i] = b[p[0] + i]
    return [f, mips, all]
func read_pkm(b):
    let kinds = ["ETC1", "ETC2rgb", "ETC2rgba", "ETC2rgba", "ETC2rgba1", "EACr", "EACrg", "EACrs", "EACrgs"]
    let k = b[6] << 8 | b[7]
    if k >= len(kinds):
        fail("Could not parse PKM file: unsupported texture format.")
    return [kinds[k], [[b[12] << 8 | b[13], b[14] << 8 | b[15], 0, len(b) - 16]], b.slice(16, len(b))]
func read_astc(b):
    let name = f"{b[4]}x{b[5]}"
    if b[6] > 1 or name not in ASTC_SIZES:
        fail(f"Could not parse .astc file: unsupported ASTC format {name}x{b[6]}.")
    let w = b[7] | b[8] << 8 | b[9] << 16
    let h = b[10] | b[11] << 8 | b[12] << 16
    let n = blocks_bytes("ASTC" .. name, w, h) * (b[13] | b[14] << 8 | b[15] << 16)
    if n + 16 > len(b):
        fail("Could not parse .astc file: file is too small.")
    return ["ASTC" .. name, [[w, h, 0, n]], b.slice(16, 16 + n)]
func read_pvr(b):
    let old = not has_bytes(b, 0, [0x50, 0x56, 0x52, 3]) and not has_bytes(b, 0, [3, 0x52, 0x56, 0x50])
    let big = has_bytes(b, 44, [0x21, 0x52, 0x56, 0x50]) if old else b[0] == 3
    let u = i => u32_at(b, i, big)
    let h = u(4) if old else u(24)
    let w = u(8) if old else u(28)
    let count = u(12) if old else u(44)
    let start = 52 + (0 if old else u(48))
    let code = {0x18: 1, 0x19: 3, 0x20: 7, 0x22: 9, 0x24: 11, 0x36: 6}[u(16) & 255] ?? -1 if old else u(8) if not big else u(12)
    if not old and (u(12) if not big else u(8)) != 0:
        code = -1
    if not old and u(32) > 1:
        fail("Image depths greater than 1 in PVR files are unsupported.")
    let f = "ASTC" .. ASTC_SIZES[code - 27] if code >= 27 and code <= 40 else PVR_FORMATS[code] if code in PVR_FORMATS else nil
    if f == nil:
        fail("Could not parse PVR file: unsupported image format.")
    if not old and u(20) in [1, 5, 9] and f in ["BC4", "BC5", "BC6h", "EACr", "EACrg"]:
        f = f .. "s"
    let mips = []
    let at = 0
    for i in range(count):
        let mw = max2(w >> i, 1)
        let mh = max2(h >> i, 1)
        let n = (mw + 15) // 16 * ((mh + 7) // 8) * 32 if f in ["PVR1rgb2", "PVR1rgba2"] else (mw + 7) // 8 * ((mh + 7) // 8) * 32 if f in UNREADABLE_FORMATS else blocks_bytes(f, mw, mh)
        mips.append([mw, mh, at, n])
        at += n
    if len(b) < start + at:
        fail("Could not parse PVR file: invalid size calculation.")
    return [f, mips, b.slice(start, start + at)]
# the formats the decoded pixels are kept in, for those with more than 8 bits or a sign
const DECODED_AS = {"BC4s": "r32f", "BC5s": "rg32f", "EACr": "r32f", "EACrs": "r32f", "EACrg": "rg32f", "EACrgs": "rg32f", "BC6h": "rgba32f", "BC6hs": "rgba32f"}
export class CompressedImageData extends Data:
    let format = ""
    let fmt = "rgba8"
    let mips = []
    override func init(self, b, found = nil):
        if found == nil:
            let k = compressed_kind(b)
            if k == nil:
                fail("Could not parse compressed data: Unknown format.")
            found = read_dds(b) if k == "dds" else read_pvr(b) if k == "pvr" else read_ktx(b) if k == "ktx" else read_pkm(b) if k == "pkm" else read_astc(b)
            if len(found[1]) == 0 or len(found[2]) == 0:
                fail("Could not parse compressed data: No valid data?")
        self.format = found[0]
        self.mips = found[1]
        self.bytes = found[2]
        self.fmt = DECODED_AS[self.format] ?? "rgba8"
    override func kinds(self):
        return ["CompressedImageData", "Data", "Object"]
    override func clone(self):
        return CompressedImageData(nil, [self.format, self.mips, _ldata.bytes(self.bytes)])
    func mip(self, n):
        n ??= 1
        if n < 1 or n > len(self.mips):
            fail(f"Mipmap level {n} does not exist")
        return self.mips[to_int(n) - 1]
    func getWidth(self, n = nil):
        return self.mip(n)[0]
    func getHeight(self, n = nil):
        return self.mip(n)[1]
    func getDimensions(self, n = nil):
        let m = self.mip(n)
        return [m[0], m[1]]
    func getFormat(self):
        return self.format
    func getMipmapCount(self):
        return len(self.mips)
    # the first level as pixels
    func pixels(self):
        if self.format in UNREADABLE_FORMATS:
            fail(f"Cannot create image: {self.format} images are not supported on this system.")
        let [w, h, at, n] = self.mips[0]
        let px = pixel_store(self.fmt, w, h)
        _gl.blocks(px, 0, 0, self.format, self.bytes, at)
        return px
    func each_level(self):
        return [CompressedImageData(nil, [self.format, [m], self.bytes]) for m in self.mips]
    func slices(self):
        return [self]
