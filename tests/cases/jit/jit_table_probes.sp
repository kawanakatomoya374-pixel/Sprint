# integer-key and string-key table reads/writes in hot loops: hits, misses, tombstones (deleted keys), colliding keys, negative keys
func ints(n):
    let t = {}
    let hits = 0
    let misses = 0
    let sum = 0
    for i in range(n):
        let k = (i * 7919) % 211 - 100
        let v = t[k]
        if v == nil:
            misses += 1
            t[k] = i
        else:
            hits += 1
            t[k] = v + 1
            sum += v
        if i % 13 == 0:
            t[k] = nil
    let c = 0
    for k, v in t:
        c += k * 3 + v
    return [hits, misses, sum, c, len(t)]

func collide(n):
    let t = {}
    let acc = 0
    for i in range(n):
        let k = (i % 40) * 4294967296
        let v = t[k]
        t[k] = i
        if v != nil:
            acc += v
    for i in range(40):
        t[i * 4294967296] = nil
    for i in range(40):
        t[i * 4294967296] = i
    for i in range(n):
        acc += t[(i % 40) * 4294967296]
    return acc

func strs(n):
    let t = {"alpha": 1, "beta": 2, "gamma": 3}
    let s = 0
    for i in range(n):
        s += t["alpha"] + t["beta"]
        t["gamma"] = i
        t["alpha"] = i % 5
        s += t["gamma"]
    t["delta"] = 4
    for i in range(n):
        let d = t["delta"]
        t["delta"] = d + 1
        s += d
    return [s, t["alpha"], t["beta"], t["gamma"], t["delta"]]

func mixed(n):
    let t = {1: "one", 2: 2.5, 3: true}
    let out = 0
    for i in range(n):
        let a = t[1 + i % 3]
        if a == nil:
            out += 100
        else:
            out += 1
        t[2] = i * 0.5
        t[4 + i % 2] = i
    return [out, t[2], t[4], t[5], len(t)]

print(ints(3000))
print(collide(500))
print(strs(400))
print(mixed(300))
