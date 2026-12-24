# more ffi views than the trace allocator has registers: loop-carried references and long-lived values go to scratch slots, view buffers are
# guarded not to overlap once per pair, stores are forwarded across stores of other views
import ffi
func run(a, b, c, d, e, n):
    let s = 0
    for r in range(300):
        for i in range(n):
            c[i + 1] = (e[i + 0] - 1) & 1023
            d[i + 0] = (e[i + 0] + b[i + 1]) & 1023
            s += a[i]
    return s
func run4(a, b, c, d, n):
    for r in range(3000):
        for i in range(n):
            a[i] = i + r
            b[i] = a[i] * 2
            c[i] = b[i] + a[i + 1]
            d[i] = c[i] - b[i + 1]
let N = 1000
let a = ffi.new("int32_t[?]", N)
let b = ffi.new("int32_t[?]", N)
let c = ffi.new("int32_t[?]", N)
let d = ffi.new("int32_t[?]", N)
let e = ffi.new("int32_t[?]", N)
for i in range(N):
    a[i] = i
    b[i] = i * 5
    e[i] = i * 3
print(run(a, b, c, d, e, 60))
run4(a, b, c, d, 998)
let t = 0
for i in range(998):
    t += (a[i] + b[i] * 3 + c[i] * 5 + d[i] * 7) & 0xffff
print(t, c[10], d[500])
# overlapping views of one buffer must still be seen as overlapping
let buf = ffi.new("int32_t[?]", 200)
let p = ffi.cast("int32_t *", buf)
let q = p + 1
func alias(p, q, n):
    for r in range(300):
        for i in range(n):
            p[i] = i + r
            q[i] = p[i + 1] + 1
alias(p, q, 100)
print(buf[0], buf[50], buf[99], buf[100])
