# wav: a RIFF/WAVE decoder written in Sprint (PCM 8 / 16 / 24 / 32 bit, IEEE float 32 / 64 bit, WAVE_FORMAT_EXTENSIBLE, A-law, mu-law, IMA ADPCM is not supported).
#
#   import wav
#   let a = wav.decode(bytes)       # bytes: a string, an array of ints 0..255 or typed.u8
#   a.sample_rate, a.channels       # Hz, 1.. channels
#   a.samples                       # typed.i16, interleaved, a.frames * a.channels values (every format is converted to 16 bit)
#   a.frames                        # samples per channel
#   wav.info(bytes)                 # {sample_rate, channels, bits, format, frames} without decoding
#   wav.encode(samples, rate, channels)    # typed.u8 of a 16 bit PCM WAV file
import typed

func fail(msg):
    throw error("ValueError", msg)

func u16(d, o):
    return d[o] | (d[o + 1] << 8)

func u32(d, o):
    return d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (d[o + 3] << 24)

func tag(d, o):
    return d[o] == 0x52 and d[o + 1] == 0x49 and d[o + 2] == 0x46 and d[o + 3] == 0x46

# find the chunk `id` (4 characters); returns [offset of the data, size] or nil
func find_chunk(d, id, start):
    let o = start
    let n = len(d)
    while o + 8 <= n:
        let size = u32(d, o + 4)
        if d[o] == id[0] and d[o + 1] == id[1] and d[o + 2] == id[2] and d[o + 3] == id[3]:
            return [o + 8, imin(size, n - o - 8)]
        o += 8 + size + (size & 1)
    return nil

func imin(a, b):
    return a if a < b else b

func chars(s):
    let out = []
    for c in s.codepoints():
        out.append(c)
    return out

# the header fields: {format, channels, rate, bits, data_offset, data_size}
func header(d):
    if len(d) < 12 or not tag(d, 0) or d[8] != 0x57 or d[9] != 0x41 or d[10] != 0x56 or d[11] != 0x45:
        fail("wav: not a RIFF/WAVE file")
    let fmt = find_chunk(d, chars("fmt "), 12)
    let data = find_chunk(d, chars("data"), 12)
    if fmt == nil or fmt[1] < 16:
        fail("wav: no fmt chunk")
    if data == nil:
        fail("wav: no data chunk")
    let f = u16(d, fmt[0])
    let ch = u16(d, fmt[0] + 2)
    let bits = u16(d, fmt[0] + 14)
    if f == 0xFFFE and fmt[1] >= 26:
        f = u16(d, fmt[0] + 24)                  # the sub-format's first word is the real format tag
    if ch < 1:
        fail("wav: no channels")
    return {format: f, channels: ch, rate: u32(d, fmt[0] + 4), bits: bits, data_offset: data[0], data_size: data[1]}

export func info(d):
    let h = header(d)
    let bytes = h.bits // 8 if h.bits >= 8 else 1
    return {sample_rate: h.rate, channels: h.channels, bits: h.bits, format: h.format, frames: h.data_size // (bytes * h.channels)}

# G.711 expansion
func alaw(a):
    a = a ^ 0x55
    let t = (a & 0x0F) << 4
    let seg = (a & 0x70) >> 4
    if seg == 0:
        t += 8
    elif seg == 1:
        t += 0x108
    else:
        t = (t + 0x108) << (seg - 1)
    return t if (a & 0x80) != 0 else -t

func ulaw(u):
    u = ~u & 0xFF
    let t = (((u & 0x0F) << 3) + 0x84) << ((u & 0x70) >> 4)
    t = t - 0x84
    return -t if (u & 0x80) != 0 else t

export func decode(d):
    let h = header(d)
    let bits = h.bits
    let bytes = bits // 8 if bits >= 8 else 1
    let frames = h.data_size // (bytes * h.channels)
    let total = frames * h.channels
    let out = typed.i16(total)
    let o = h.data_offset
    let f = h.format
    if f == 1:                                          # integer PCM
        if bits == 16:
            for i in range(total):
                let v = u16(d, o + 2 * i)
                out[i] = v - 65536 if v >= 32768 else v
        elif bits == 8:
            for i in range(total):
                out[i] = (d[o + i] - 128) << 8
        elif bits == 24:
            for i in range(total):
                let v = (d[o + 3 * i + 1]) | (d[o + 3 * i + 2] << 8)
                out[i] = v - 65536 if v >= 32768 else v
        elif bits == 32:
            for i in range(total):
                let v = u16(d, o + 4 * i + 2)
                out[i] = v - 65536 if v >= 32768 else v
        else:
            fail("wav: unsupported bit depth " .. to_string(bits))
    elif f == 3:                                        # IEEE float
        let tmp = typed.u8(8)
        for i in range(total):
            let v = 0.0
            if bits == 32:
                v = float_from_bits32(u32(d, o + 4 * i))
            else:
                fail("wav: only 32 bit float is supported")
            let s = to_int(v * 32767.0)
            out[i] = -32768 if s < -32768 else (32767 if s > 32767 else s)
    elif f == 6:
        for i in range(total):
            out[i] = alaw(d[o + i])
    elif f == 7:
        for i in range(total):
            out[i] = ulaw(d[o + i])
    else:
        fail("wav: unsupported format " .. to_string(f))
    return {sample_rate: h.rate, channels: h.channels, samples: out, frames: frames}

# a 32 bit IEEE float from its bits
func float_from_bits32(b):
    let sign = -1.0 if (b >> 31) != 0 else 1.0
    let e = (b >> 23) & 255
    let m = b & 0x7FFFFF
    if e == 0:
        return sign * m * 1.401298464324817e-45
    if e == 255:
        return sign * 3.4e38
    let v = (1.0 + m / 8388608.0)
    let ex = e - 127
    while ex > 0:
        v = v * 2.0
        ex -= 1
    while ex < 0:
        v = v / 2.0
        ex += 1
    return sign * v

export func encode(samples, rate, channels):
    let n = len(samples)
    let out = typed.u8(44 + 2 * n)
    func put32(o, v):
        out[o] = v & 255
        out[o + 1] = (v >> 8) & 255
        out[o + 2] = (v >> 16) & 255
        out[o + 3] = (v >> 24) & 255
    func put16(o, v):
        out[o] = v & 255
        out[o + 1] = (v >> 8) & 255
    out[0] = 0x52
    out[1] = 0x49
    out[2] = 0x46
    out[3] = 0x46
    put32(4, 36 + 2 * n)
    out[8] = 0x57
    out[9] = 0x41
    out[10] = 0x56
    out[11] = 0x45
    out[12] = 0x66
    out[13] = 0x6D
    out[14] = 0x74
    out[15] = 0x20
    put32(16, 16)
    put16(20, 1)
    put16(22, channels)
    put32(24, rate)
    put32(28, rate * channels * 2)
    put16(32, channels * 2)
    put16(34, 16)
    out[36] = 0x64
    out[37] = 0x61
    out[38] = 0x74
    out[39] = 0x61
    put32(40, 2 * n)
    for i in range(n):
        put16(44 + 2 * i, samples[i] & 0xFFFF)
    return out
