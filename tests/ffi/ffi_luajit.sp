# LuaJIT-style ffi: ffi.C, ffi.load, typeof / istype / alignof, subscripting and pointer arithmetic, casts, metatype, [?] arrays
import ffi
ffi.cdef("struct Pt { double x, y; }; typedef struct Pt Pt; double sqrt(double); int abs(int); size_t strlen(const char *s); int64_t sum10(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g, int64_t h, int64_t i, int64_t j);")
print(ffi.C.sqrt(2.0) > 1.41, ffi.C.abs(-5), ffi.C.strlen("hello"))
let m = ffi.load("m")
print(m.sqrt(16.0))
print(ffi.os, ffi.arch == "x64" or ffi.arch == "arm64")
print(ffi.sizeof("Pt"), ffi.alignof("Pt"), ffi.alignof("char"), ffi.sizeof("int[10]"))
let a = ffi.new("int[?]", 5)
for i in range(5):
    a[i] = i * i
print(a[3], len(a), a.to_array())
let b = ffi.new("int[3]", [7, 8, 9])
print(b[0] + b[1] + b[2])
let ps = ffi.new("Pt[3]", [{x: 1.0, y: 2.0}, {x: 3.0, y: 4.0}])
ps[2].x = 5.5
print(ps[0].x, ps[1].y, ps[2].x, len(ps))
let pt = ffi.typeof("Pt")
let q = pt.new({x: 3.0, y: 4.0})
print(pt.size, ffi.istype("Pt", q), ffi.istype(pt, a), ffi.istype("int[5]", a), ffi.istype("int[4]", a), ffi.istype("double", 1.5), ffi.istype("int", 1.5))
let p = ffi.cast("int *", a)
print(p[2], (p + 3)[0], (p + 4) - p, ffi.istype("int *", p), ffi.istype("double *", p))
p[0] = 42
print(a[0])
let v = ffi.cast("void *", a)
print(ffi.tonumber(v) == ffi.addr(a), v.is_null(), ffi.cast("void *", 0).is_null())
let s = ffi.cast("char *", "hi there")
print(s.str(), s.str(2), s[1])
print(ffi.cast("uint8_t", 300), ffi.cast("int8_t", 200), ffi.cast("int", 2.9), ffi.cast("double", 3), ffi.cast("uint32_t", -1))
let buf = ffi.new("char[16]")
ffi.copy(buf, "abc")
print(buf.str(), ffi.string(buf), ffi.string(buf, 2))
ffi.metatype("Pt", {
    __index: {len2: self => self.x * self.x + self.y * self.y, scale: (self, k) => self.x * k},
    __add: (a, b) => ffi.new("Pt", {x: a.x + b.x, y: a.y + b.y}),
    __mul: (a, k) => ffi.new("Pt", {x: a.x * k, y: a.y * k}),
    __len: self => 2,
    __tostring: self => "Pt(" .. to_string(self.x) .. ", " .. to_string(self.y) .. ")"
})
let u = ffi.new("Pt", {x: 1.0, y: 2.0})
let w = u + q
print(w.x, w.y, u.len2(), u.scale(3.0), (u * 2.0).y, len(u), w.tostring())
let lib = ffi.open(nil)
