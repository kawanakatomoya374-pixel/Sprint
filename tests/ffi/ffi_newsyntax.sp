import ffi
ffi.cdef("struct Pt { double x, y; }; typedef struct Pt Pt;")
let n = 5
let a = new int[n]
for i in range(n):
    a[i] = i * i
print(a[3], len(a))
let b = new int[] [7, 8, 9]
print(b[0] + b[2], len(b))
let c = new int[3]
print(len(c))
let p = new Pt {x: 1.5, y: 2.5}
print(p.x, p.y)
let ps = new Pt[2] [{x: 1.0, y: 2.0}, {x: 3.0, y: 4.0}]
print(ps[1].y)
let d = new "unsigned char"[8]
print(len(d))
let e = new Pt[n]
print(len(e))
let f = new double
print(f[0])
let g = new int[n] [1, 2, 3, 4, 5]
print(g[4])
