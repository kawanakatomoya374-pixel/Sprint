# tables that grow under consecutive keys inside traces: every kind of value, next to writes under names
func fill(n, base, kind):
    let t = {}
    for i in range(n):
        if kind == 0:
            t[base + i] = i
        elif kind == 1:
            t[base + i] = i * 0.5
        else:
            t[base + i] = i % 3 == 0
    return t
for base in [0, 1, -20, 9223372036854770000]:
    for kind in range(3):
        let t = fill(3000, base, kind)
        print(len(t), t[base], t[base + 1500], t[base + 2999], t[base + 3000])
# objects: the collector must see what a trace stored in an old table
func objs(n):
    let t = {}
    let src = [[k] for k in range(50)]
    for i in range(n):
        t[i] = src[i % 50]
    return t
let o = objs(4000)
let junk = []
for i in range(20000):
    junk = [i, [i]]
print(len(o), o[0], o[1234], o[3999])
func push(q, v):
    q["n"] = q["n"] + 1
    q[q["n"]] = v
    q["last"] = v
    return q["n"]
let q = {"n": 0, "last": 0}
for i in range(5000):
    push(q, i * 0.25)
print(q["n"], q["last"], q[1], q[5000], len(q))
# the values of a run change type, then the run gets a gap
func change(t, n):
    for i in range(n):
        t[i] = i * 0.5
    return t
let c = change(fill(2000, 0, 0), 2500)
print(len(c), c[3], c[1999], c[2499])
c[2600] = 1
c = change(c, 2700)
print(len(c), c[2600], c[2699], c[2700])
let keys = 0
for k, v in c:
    keys = keys + k
print(keys)
