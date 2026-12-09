import ffi
let a = ffi.new("int32_t[?]", 1000)
let b = ffi.new("int32_t[?]", 1000)
let s = 0
for r in range(3000):
    for i in range(999):
        a[i] = i + r
        s += b[i]
        b[i] = a[i] + 1
        s += a[i + 1]
print(s)
# aliasing: same buffer through two views
let c = ffi.new("int32_t[?]", 1000)
let d = c
let t = 0
for r in range(3000):
    for i in range(999):
        c[i] = i
        t += d[i] + d[i + 1]
print(t)
