from math import floor, ceil, trunc, round, abs, min2, max2, clamp, sqrt, sin
import math
func a(n):
    let s = 0
    let f = 0.0
    for i in range(n):
        let x = to_float(i) * 0.37 - 40.0
        s += floor(x) + 2 * ceil(x) + 3 * trunc(x) + 5 * round(x) + to_int(x * 1.5)
        s += abs(i - 100) + min2(i, 77) + max2(i % 13, 5) + clamp(i, 10, 50)
        f += abs(x) + min2(x, 3.5) + max2(-x, -2.25) + clamp(x, -1.0, 1.0) + sqrt(abs(x)) + sin(x)
        f += math.min(x, 1.0) + math.max(x, 2.0) + math.clamp(x, 0.0, 5.0)
    return [s, f]
func b(i):
    let x = to_float(i) * 0.5 - 40.0
    return floor(x) + 2 * ceil(x) + 3 * trunc(x) + 5 * round(x) + max2(i, 3) + min2(3, i) + abs(-i)
func c(x):
    return [floor(x), ceil(x), trunc(x), round(x), abs(x), min2(x, 0.0), max2(0.0, x)]
print(a(3000))
let t = 0
for i in range(3000):
    t += b(i)
print(t)
for x in [0.5, -0.5, 1.5, -1.5, 2.5, -0.0, 0.0, 1e15, -1e15, 4e18, -4e18, 9e18, -3.0]:
    for k in range(60):
        c(x)
    print(c(x))
for x in [math.nan, math.inf, -math.inf, 1e19]:
    for f in [floor, ceil, trunc, round]:
        try:
            print(f(x))
        catch e:
            print(e.message)
    print(min2(x, 1.0), max2(1.0, x), min2(1.0, x))
for i in range(3000):
    let q = 1.0
    if i == 2500:
        q = math.nan
    let m = min2(q, 2.0) + max2(2.0, q) + min2(2.0, q)
    if m != 4.0:
        print(i, m)
