# native subscripting and field access of ffi views (also in compiled code), with the error cases
import ffi
ffi.cdef("struct Pt { double x, y; int n; };")
let a = ffi.new("int[?]", 100)
let p = ffi.new("struct Pt", {x: 1.0, y: 2.0})
let tot = 0
for k in range(3000):
    for i in range(100):
        a[i] = i + k
        tot += a[i]
    p.x = p.x + 1.0
    p.n = k
print(tot, p.x, p.n)
try:
    a[100] = 1
catch e:
    print(e.message)
try:
    p.n = "x"
catch e:
    print(e.message)
