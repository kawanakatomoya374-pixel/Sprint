# the Brotli (RFC 7932) and Zstandard (RFC 8878) decoders used for certificate compression (RFC 8879), against vectors made by the reference encoders
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/compress_test.sp
import fs
import sslcore

const DIR = "sprintssl/tests/data/compress/"
let fails = 0
func check(ok, what):
    print(("ok   " if ok else "FAIL ") .. what)
    if not ok:
        fails += 1

let names = ["empty", "one", "rle", "prose2k", "prose20k", "cert", "utf8", "random1k"]
for n in names:
    let raw = fs.read_bytes(DIR .. n .. ".raw")
    for ext in ["br", "br0"]:
        let got = sslcore.brotli_decode(fs.read_bytes(DIR .. n .. "." .. ext), 1 << 20)
        check(got != nil and sslcore.eq(got, raw), "brotli " .. n .. "." .. ext)
    for ext in ["zst", "zst1"]:
        let got = sslcore.zstd_decode(fs.read_bytes(DIR .. n .. "." .. ext), 1 << 20)
        check(got != nil and sslcore.eq(got, raw), "zstd " .. n .. "." .. ext)

# the encoders: our own output decodes back (the reference decoders are checked by interop and a python harness)
for n in names:
    let raw = fs.read_bytes(DIR .. n .. ".raw")
    let br = sslcore.brotli_encode(raw)
    let zs = sslcore.zstd_encode(raw)
    check(sslcore.eq(sslcore.brotli_decode(br, 1 << 20), raw), "brotli encode round trip " .. n .. " (" .. to_string(len(raw)) .. " -> " .. to_string(len(br)) .. ")")
    check(sslcore.eq(sslcore.zstd_decode(zs, 1 << 20), raw), "zstd encode round trip " .. n .. " (" .. to_string(len(raw)) .. " -> " .. to_string(len(zs)) .. ")")
let prose = fs.read_bytes(DIR .. "prose20k.raw")
check(len(sslcore.brotli_encode(prose)) < len(prose) / 4, "brotli encoder really compresses prose")
check(len(sslcore.zstd_encode(prose)) < len(prose) / 3, "zstd encoder really compresses prose")

# limits and damage: the output cap holds, truncated or flipped data is refused (never a crash)
let big = fs.read_bytes(DIR .. "prose20k.br")
check(sslcore.brotli_decode(big, 1000) == nil, "brotli: output over the cap is refused")
let bz = fs.read_bytes(DIR .. "prose20k.zst")
check(sslcore.zstd_decode(bz, 1000) == nil, "zstd: output over the cap is refused")
check(sslcore.brotli_decode(big.slice(0, len(big) // 2), 1 << 20) == nil, "brotli: truncated stream")
check(sslcore.zstd_decode(bz.slice(0, len(bz) // 2), 1 << 20) == nil, "zstd: truncated stream")
check(sslcore.zstd_decode(sslcore.from_str("not zstd data"), 1 << 20) == nil, "zstd: bad magic")
let bad = 0
for i in range(40):
    let c = big.slice(0)
    c[(i * 97) % len(c)] = c[(i * 97) % len(c)] ^ (1 << (i % 8))
    let r = sslcore.brotli_decode(c, 1 << 20)
    if r != nil and len(r) > (1 << 20):
        bad += 1
check(bad == 0, "brotli: damaged streams do not run away")
print("true" if fails == 0 else "false")
