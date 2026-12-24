import random
import time
# random table work against a model kept in two arrays
func step(seed, n, base, spread):
    random.seed(seed)
    let t = {}
    let keys = []
    let vals = []
    func find(k):
        for i in range(len(keys)):
            if keys[i] == k:
                return i
        return -1
    for it in range(n):
        let op = random.int(0, 9)
        let k = base + random.int(0, spread)
        if op < 5:
            k = base + len(keys)
        if op == 5:
            k = base + len(keys) - 1
        let at = find(k)
        if op < 5 or op == 8:
            t[k] = it
            if at < 0:
                keys.append(k)
                vals.append(it)
            else:
                vals[at] = it
        elif op == 5 or (op == 6 and it % 7 == 0):
            t[k] = nil
            if at >= 0:
                keys.remove_at(at)
                vals.remove_at(at)
        elif op == 7:
            let want = nil
            if at >= 0:
                want = vals[at]
            assert t[k] == want, f"get {k} {t[k]} {want}"
            assert has(t, k) == (at >= 0), "has"
            assert t["x"] == nil and t[1.5] == nil, "other keys"
        elif op == 9 and it % 41 == 0:
            t["x"] = 1
            t["x"] = nil
        assert len(t) == len(keys), f"len {len(t)} {len(keys)}"
    let a = []
    for k in t:
        a.append([k, t[k]])
    let b = []
    for i in range(len(keys)):
        b.append([keys[i], vals[i]])
    return [to_string(a), to_string(b), a, b]
for seed in range(120):
    let base = [0, 1, -5, 9223372036854775000, -9223372036854775000][seed % 5]
    let r = step(seed, 300, base, [3, 12, 60][seed % 3])
    assert len(r[2]) == len(r[3]), "count"
    assert r[0] == r[1], f"seed {seed}: order\n{r[0]}\n{r[1]}"
print("ok")
