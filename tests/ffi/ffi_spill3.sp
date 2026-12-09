import ffi
func run(a, b, c, d, e, f, g):
    let s = 0
    for r in range(300):
        for i in range(998):
            a[i] = i + r
            b[i] = a[i] * 2
            c[i] = b[i] + a[i + 1]
            d[i] = c[i] - b[i + 1]
            e[i] = d[i] + c[i + 1] + a[i]
            f[i] = e[i] ^ d[i + 1]
            g[i] = f[i] * 0.5 + e[i + 1]
            s += f[i] + g[i + 1]
    return s
let N=1000
let a = ffi.new("int32_t[?]", N)
let b = ffi.new("int32_t[?]", N)
let c = ffi.new("int32_t[?]", N)
let d = ffi.new("int32_t[?]", N)
let e = ffi.new("int32_t[?]", N)
let f = ffi.new("int32_t[?]", N)
let g = ffi.new("double[?]", N)
print(run(a,b,c,d,e,f,g))
