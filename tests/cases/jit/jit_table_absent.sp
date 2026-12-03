# t[k] read as absent, then t[k] stored, in compiled loops: the store must not duplicate or lose keys, also when the table changes in between
let t = {}
let u = {}
let hits = 0
for i in range(3000):
    let k = (i * 7919) % 1009
    let v = t[k]
    if v == nil:
        t[k] = i
    else:
        hits += 1
        t[k] = v + 1
    if i % 500 == 499:
        u[k] = 1          # another table between a lookup and a store
let n = 0
let s = 0
for k, v in t:
    n += 1
    s += k * 3 + v
print(hits, len(t), n, s, len(u))
let w = {}
for i in range(2000):
    let k = i % 37
    let a = w[k]
    w[i + 100000] = i      # the table grows between the failed lookup and the store of k
    if a == nil:
        w[k] = i
print(len(w), w[5], w[36])
