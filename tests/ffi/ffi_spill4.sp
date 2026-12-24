import ffi
func run(a, b, c, d, n):
    let s0 = 0.0
    let s1 = 0.0
    let s2 = 0.0
    let s3 = 0.0
    let s4 = 0.0
    let s5 = 0.0
    let s6 = 0.0
    let s7 = 0.0
    let s8 = 0.0
    let s9 = 0.0
    let s10 = 0.0
    let s11 = 0.0
    let s12 = 0.0
    let s13 = 0.0
    let s14 = 0.0
    let s15 = 0.0
    for r in range(200):
        for i in range(n):
            let x = a[i]
            let y = b[i]
            let z = c[i]
            let w = d[i]
            s0 += x * y
            s1 += y * z
            s2 += z * w
            s3 += w * x
            s4 += x * z
            s5 += y * w
            s6 += x + y
            s7 += z + w
            s8 += x - w
            s9 += y - z
            s10 += x * x
            s11 += y * y
            s12 += z * z
            s13 += w * w
            s14 += x * y * z
            s15 += y * z * w
    return s0 + s1 + s2 + s3 + s4 + s5 + s6 + s7 + s8 + s9 + s10 + s11 + s12 + s13 + s14 + s15
let N = 1000
let a = ffi.new("double[?]", N)
let b = ffi.new("double[?]", N)
let c = ffi.new("double[?]", N)
let d = ffi.new("double[?]", N)
for i in range(N):
    a[i] = i * 0.5
    b[i] = i * 0.25 + 1
    c[i] = 2.0 - i * 0.125
    d[i] = i * 0.0625
print(run(a, b, c, d, 998))
