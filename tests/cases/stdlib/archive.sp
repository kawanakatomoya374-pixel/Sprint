# the archive module: checksums, deflate / inflate at every level, gzip, zlib, xz (made by other tools), tar and zip round trips
import archive
import compress
import sslcore
import typed

let text = "sprint archive test line\n".repeat(40)
func same(a, b):
    if len(a) != len(b):
        return false
    for i in range(len(a)):
        if a[i] != b[i]:
            return false
    return true

print(compress.crc32("hello"), compress.adler32("hello"), compress.crc32("world", compress.crc32("hello ")) == compress.crc32("hello world"))
let src = sslcore.from_str(text)
for lv in [0, 1, 6, 9]:
    let z = compress.deflate(src, lv)
    print("deflate", lv, same(compress.inflate(z)[0], src), len(z) < len(src) or lv == 0)
print("empty", len(compress.inflate(compress.deflate("", 6))[0]))
print("xz crc64", same(archive.unxz(sslcore.unhex("fd377a585a000004e6d6b4460200210116000000742fe5a3e003e700255d00399c0a942d68d34f6c8f79325d9ba69119f599658686e31f0ba99a61c9cbdbdb67d140c4000000000088a4994fa2e71c74000141e807000000b3b92282b1c467fb020000000004595a")), src))
print("xz crc32", same(archive.unxz(sslcore.unhex("fd377a585a0000016922de360200210116000000742fe5a3e003e700255d00399c0a942d68d34f6c8f79325d9ba69119f599658686e31f0ba99a61c9cbdbdb67d140c400000000002d69a9f600013de8070000000974c2fe3e300d8b020000000001595a")), src))
print("gunzip", same(archive.gunzip(sslcore.unhex("1f8b08000000000002ff2b2e28cacc2b51482c4acec82c4b5528492d2e51c8c9cc4be52a1e9518951895182e12002d69a9f6e8030000")), src))
let g = archive.gzip(text, 6, "a.txt", 1000)
print("gzip", same(archive.gunzip(g), src), archive.gunzip_members(g)[0].name, archive.gunzip_members(g)[0].mtime, archive.detect(g))
print("zlib", same(archive.zlib_unpack(archive.zlib_pack(text)), src))
let entries = [{name: "d", kind: "dir"}, {name: "d/a.txt", data: text, mtime: 1700000000}, {name: "d/l", kind: "symlink", link: "a.txt"}, {name: "d/" .. "x".repeat(120), data: "long"}]
let t = archive.tar_build(entries)
print("tar", len(t) % 512, archive.detect(t))
for e in archive.tar_list(t):
    print(" ", e.kind, e.size, e.mode, e.mtime, e.link, len(e.name))
print("tar data", same(archive.tar_data(t, archive.tar_list(t)[1]), src))
let z2 = archive.zip_build(entries, 6)
print("zip", archive.detect(z2))
for e in archive.zip_list(z2):
    print(" ", e.kind, e.size, e.method, e.mtime, len(e.name))
print("zip data", same(archive.zip_data(z2, archive.zip_list(z2)[1]), src))
let un = archive.unpack(archive.gzip(t))
print("tar.gz", len(un), un[1].name, same(un[1].data, src))
try:
    archive.gunzip(typed.u8([1, 2, 3]))
catch e:
    print("error", e.kind)
