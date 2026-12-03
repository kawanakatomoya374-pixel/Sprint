# table[int] reads and in-place writes are probed inline by the region JIT; absent keys, deletions, growth and value types go the long way
let t = {}
let s = 0
for i in range(5000):
    t[i % 700] = (t[i % 700] ?? 0) + i
for i in range(700):
    s += t[i]
print(len(t), s)
# negative and large keys, tombstones after a delete, re-insert
let u = {}
for i in range(3000):
    u[i * 7919 - 9000] = i
for i in range(0, 3000, 3):
    u[i * 7919 - 9000] = nil
let hit = 0
let miss = 0
for i in range(3000):
    let v = u[i * 7919 - 9000]
    if v == nil:
        miss += 1
    else:
        hit += v
print(len(u), hit, miss)
for i in range(3000):
    u[i * 7919 - 9000] = i * 2
let tot = 0
for i in range(3000):
    tot += u[i * 7919 - 9000]
print(len(u), tot)
# the value type changes: float, bool, string, array, nil
let w = {}
for i in range(100):
    w[i] = i
for r in range(4):
    for i in range(100):
        if r == 0:
            w[i] = i * 0.5
        elif r == 1:
            w[i] = i % 2 == 0
        elif r == 2:
            w[i] = "s" .. i
        else:
            w[i] = [i]
print(w[0], w[1], w[99], len(w))
let cnt = 0
for i in range(100):
    w[i] = nil
    cnt += 1
print(len(w), cnt, w[5])
# float keys that are whole numbers, and non-int keys, stay on the helper
let x = {}
for i in range(200):
    x[i] = i
let fs = 0
for i in range(200):
    fs += x[i + 0.0]
print(fs)
# a key that is not there reads nil and writing it grows the table while a loop runs
let g = {}
let gs = 0
for i in range(20000):
    g[i] = (g[i] ?? 0) + 1
    g[i] = g[i] + i
for i in range(20000):
    gs += g[i]
print(len(g), gs)
# keys of a table with string keys only
let ss = {a: 1, b: 2}
let sv = 0
for i in range(2000):
    sv += (ss[i] ?? 0) + 1
print(sv)
