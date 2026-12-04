let t = {}
func touch(k, v):
    let x = t[k] ?? -1
    if x < 0:
        t[k] = v
    else:
        t[k] = x + v
    return x
let s = 0
for r in range(6000):
    s += touch(r % 997, r)
    s += touch((r * 7) % 1013, 1)
    if r % 5 == 0:
        t[(r * 3) % 997] = nil
    if r % 11 == 0:
        t[r] = r
print(s, len(t))

# a get that misses, other inserts, then a set of the same key
let u = {}
let c = 0
func g(k):
    let a = u[k] ?? 0
    u[k + 1000] = k
    u[k] = a + 1
    return a
for r in range(4000):
    c += g(r % 300) + g(r % 300)
print(c, len(u))
