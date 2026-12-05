import ffi
ffi.cdef("struct V2 { double x, y; }; struct IP { int a; int b; }; struct Mix { int64_t n; double d; }; struct Big { int64_t a, b, c; };")
ffi.cdef("struct V2 v2_apply(struct V2 (*f)(struct V2, struct V2), double a, double b);")
ffi.cdef("int ip_apply(struct IP (*f)(struct IP, int), int a, int b);")
ffi.cdef("int64_t big_apply(struct Big (*f)(struct Big)); double mix_apply(struct Mix (*f)(struct Mix));")
let lib = ffi.open("build/libctest.so")
let f = lib.bind(["v2_apply", "ip_apply", "big_apply", "mix_apply"])

# DD: two SSE eightbytes in, two out
let r = f.v2_apply((a, b) => {x: a.x + b.x, y: a.y * b.y}, 2.0, 4.0)
print(r.x, r.y)
# one INTEGER eightbyte plus a scalar
print(f.ip_apply((p, k) => {a: p.b + k, b: p.a}, 5, 6))
# MEMORY class (24 bytes): in on the stack, out through the hidden pointer
print(f.big_apply(b => {a: b.c, b: b.b, c: b.a}))
# INTEGER + SSE mix
print(f.mix_apply(m => {n: m.n * 2, d: m.d + 1.0}))
# a returned ffi.new struct works too
func swap(p, k):
    let o = ffi.new("struct IP")
    o.a = p.b
    o.b = p.a + k
    return o
print(f.ip_apply(swap, 1, 2))
