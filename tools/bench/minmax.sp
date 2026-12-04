import math
let n = 500000
let a = []
let seed = 11
for i in range(n):
    seed = (seed * 75 + 74) % 65537
    a.append(seed / 65537.0)
let lo = 2.0
let hi = -1.0
let sum = 0.0
for r in range(12):
    for i in range(n):
        let x = a[i]
        if x < lo:
            lo = x
        if x > hi:
            hi = x
        sum += x
print(math.floor(lo * 1000000), math.floor(hi * 1000000), math.floor(sum))
