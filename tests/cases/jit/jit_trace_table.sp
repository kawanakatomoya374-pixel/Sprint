let t = {}
let x = 1
let hits = 0
for i in range(5000):
    x = (x * 16807) % 2147483647
    let k = x % 600
    let v = t[k]
    if v == nil:
        t[k] = i
    else:
        hits += 1
        t[k] = v + 1
print(hits, x, len(t))
