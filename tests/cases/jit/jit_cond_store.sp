# `if cond: a[i] = v` inside a hot loop, taken and not taken in changing proportions
let n = 400
let d = []
for i in range(n):
    d.append((i * 37) % 101)
let best = []
for i in range(n):
    best.append(50)
for rep in range(30):
    for i in range(n):
        let v = d[i] - rep
        if v < best[i]:
            best[i] = v
let s = 0
for i in range(n):
    s += best[i]
print(s)

# floats, and an index that is out of range only on the iterations where the store is skipped
let f = [0.5, 1.5, 2.5, 3.5]
for r in range(3000):
    for i in range(4):
        let w = f[i] * 1.0
        if w > 1.9:
            f[i] = w - 1.0
print(f)

let g = [1, 2, 3, 4, 5, 6]
let hits = 0
for r in range(4000):
    for i in range(6):
        let k = g[i]
        if k > 3:
            g[i] = k - 1
            hits += 1
print(g, hits)
