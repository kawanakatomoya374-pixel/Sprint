# `a[i] += v` reads and writes one element: the second bounds / type check is skipped, the first still guards
func bump(a, i, k):
    a[i] += k
    return a[i]
func run(a, n):
    let s = 0
    for r in range(n):
        for i in range(len(a)):
            a[i] += i + 1
            a[i] -= 1
        s += a[r % len(a)]
    return s
let a = [0, 0, 0, 0, 0]
print(run(a, 3000), a)
let f = [0.5, 1.5]
for r in range(3000):
    f[r % 2] += 0.25
print(f)
let b = [1, 2, 3]
for r in range(3000):
    bump(b, r % 3, 1)
print(b)
let ok = 0
for r in range(200):
    try:
        bump(b, 3 + r % 2, 1)
    catch e:
        ok += 1
print(ok, b)
let m = [1, 2, 3]
for r in range(300):
    m[r % 3] += 1
    if r == 299:
        m[1] = 2.5
print(m)
