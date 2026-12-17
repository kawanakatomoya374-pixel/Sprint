# a loop over three ffi arrays that needs more registers than the trace allocator has: long-lived values are spilled to scratch slots
import ffi
func run(a, b, c, n):
    for r in range(3000):
        for i in range(n):
            a[i] = i + r
            b[i] = a[i] * 2
            c[i] = b[i] + a[i + 1]
let N = 1000
let a = ffi.new("int32_t[?]", N)
let b = ffi.new("int32_t[?]", N)
let c = ffi.new("int32_t[?]", N)
run(a, b, c, 998)
let sa = 0
let sb = 0
let sc = 0
for i in range(998):
    sa += a[i]
    sb += b[i]
    sc += c[i]
print(sa, sb, sc, a[997], b[0], c[500])
