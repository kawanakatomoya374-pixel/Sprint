# tables with float, bool and object keys in hot loops: reads, writes, inserts, absent keys, deletes, -0.0, whole floats, nan
import math
class Key:
    let n = 0
    func init(self, n):
        self.n = n
func floats(n):
    let t = {}
    for i in range(n):
        t[i * 0.5 + 0.25] = i
    let s = 0
    for r in range(20):
        for i in range(n):
            s += t[i * 0.5 + 0.25]
            t[i * 0.5 + 0.25] = i + r
    let miss = 0
    for i in range(n):
        if t[i * 0.5] == nil:
            miss += 1
    return [s, miss, len(t)]
func whole(n):
    let t = {}
    for i in range(n):
        t[i * 1.0] = i          # the same key as the integer i
    let s = 0
    for i in range(n):
        s += t[i]
    for i in range(n):
        t[i] = 1
    return [s, len(t), t[2.0], t[0.0], t[-0.0]]
func bools(n):
    let t = {}
    t[true] = 0
    t[false] = 0
    for i in range(n):
        t[i % 3 == 0] += i
    return [t[true], t[false]]
func objs(n):
    let ks = [Key(i) for i in range(7)]
    let t = {}
    for i in range(7):
        t[ks[i]] = 0
    for i in range(n):
        t[ks[i % 7]] += i
    let s = [t[k] for k in ks]
    let other = Key(0)
    let miss = 0
    for i in range(200):
        if t[other] == nil:
            miss += 1
        if i == 150:
            t[other] = 5
    let arrs = [[i] for i in range(3)]
    let u = {}
    for i in range(300):
        let a = arrs[i % 3]
        if u[a] == nil:
            u[a] = i
        else:
            u[a] += 1
    return [s, miss, [u[a] for a in arrs]]
func mixed(n):
    let keys = [1, 1.5, "1", true, 2.0]
    let t = {}
    let s = 0
    for i in range(n):
        let k = keys[i % 5]
        let v = t[k]
        if v == nil:
            t[k] = i
        else:
            t[k] = v + 1
            s += v
    return [s, t[1], t[1.5], t["1"], t[true], t[2]]
func dels(n):
    let t = {}
    for i in range(n):
        t[i * 0.5] = i
        if i >= 10:
            delete(t, (i - 10) * 0.5)
    let s = 0
    for k, v in t:
        s += v
    return [len(t), s]
print(floats(300), whole(300))
print(bools(3000), objs(3000))
print(mixed(3000), dels(500))
let t = {}
let bad = 0
for i in range(100):
    try:
        t[math.nan] = i
    catch e:
        bad += 1
    try:
        print(t[math.nan])
    catch e:
        bad += 1
print(len(t), bad)
