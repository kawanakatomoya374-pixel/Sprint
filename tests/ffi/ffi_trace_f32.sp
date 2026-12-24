import ffi
ffi.cdef("float sinf(float x); float powf(float x, float y); float sqrtf(float x); float fabsf(float x);")
let c = ffi.open(nil)
let sf = c.fn("sinf")
let pf = c.fn("powf")
let qf = c.fn("sqrtf")
func run(n):
    let s = 0.0
    for i in range(n):
        s += sf(to_float(i) * 0.001) + pf(1.5, to_float(i % 7)) + qf(to_float(i))
    return s
print(run(300000))
