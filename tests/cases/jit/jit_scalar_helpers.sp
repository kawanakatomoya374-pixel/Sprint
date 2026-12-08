import math
# to_int(float), abs, max, min and len of a string inside hot loops (every one of these has a JIT stencil)
func conv(x):
    return to_int(x)
func run(n):
    let acc = 0
    let fs = [0.0, 1.5, -1.5, 2.999, -2.999, 123456789.75, -123456789.75, 4503599627370496.0, 9007199254740992.0]
    for i in range(n):
        for f in fs:
            acc += conv(f) % 1000
        acc += math.abs(i - 50) + math.max(i, 40) - math.min(i, 60)
        acc += len("hello") + len("")
    return acc
print(run(200))
let big = 9.3e18
let nan = math.nan
let inf = math.inf
for i in range(300):
    let x = i * 1.0
    let a = to_int(x)
    let b = math.abs(-a)
    let c = math.max(a, b - 3)
    let d = math.min(a, c + 2)
    if i == 299:
        print(a, b, c, d)
let out = []
for v in [big, -big, nan, inf, -inf, 9223372036854775807.0, -9223372036854775808.0, 42.9]:
    for i in range(3):
        let r = try_conv(v)
        if i == 2:
            out.append(r)
print(out)
func try_conv(v):
    try:
        return to_int(v)
    catch e:
        return "err"
