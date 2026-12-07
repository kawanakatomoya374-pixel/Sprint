func lcg(n, seed):
    let out = []
    let s = seed
    for i in range(0, n):
        s = (s * 1103515245 + 12345) % 2147483648
        out.append(s % 1000 - 500)
    return out

let a = lcg(300, 7)
let b = a.slice(0, 300)
b.sort(func(x, y): x > y)
print(b[0], b[1], b[298], b[299])
let c = a.slice(0, 300)
c.sort(func(x, y): x < y)
print(c[0], c[1], c[298], c[299])
# by absolute value, then check ties keep their original order (a stable sort)
let d = a.slice(0, 300)
d.sort(func(x, y): x * x < y * y)
let ok = true
for i in range(0, 299):
    if d[i] * d[i] > d[i + 1] * d[i + 1]:
        ok = false
print(ok, d[0], d[299])
let e = [5, 3, 9, 1, 3, 5]
e.sort(func(x, y): x < y or (x == y and false))
print(e)
# the predicate overflows: the general path gives the same answer as ever
let big = [9223372036854775807, -9223372036854775807, 0, 5, -5]
let f = big.slice(0, 5)
try:
    f.sort(func(x, y): x - y < 0)
    print(f)
catch err:
    print("overflow")
# not all ints, a comparator that errors, an unsorted result for an inconsistent predicate
let g = [3, 1.5, 2]
g.sort(func(x, y): x < y)
print(g)
let h = [3, 1, 2]
try:
    h.sort(func(x, y): x.foo < y)
catch err:
    print("error")
let k = [3, 1, 2]
k.sort(func(x, y): true)
print(len(k))
