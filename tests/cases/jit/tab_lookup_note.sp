# the JIT's note of the last table lookup: `k in t`, t[k] and t[k] = v on one key, with changes in between
func count(words):
    let cnt = {}
    for w in words:
        cnt[w] = (cnt[w] if w in cnt else 0) + 1
    return cnt
func words(n, m):
    let r = []
    for i in range(n):
        r.append("w" .. (i * 7919 % m))
    return r
func memo(n, t):
    if n < 2:
        return n
    if n in t:
        return t[n]
    let r = memo(n - 1, t) + memo(n - 2, t)
    t[n] = r
    return r
func gap(t, k, other):
    # the noted key is absent, then something else changes the table
    let a = k in t
    t[other] = 5
    let b = k in t
    t[k] = nil
    let c = k in t
    t[k] = 7
    let d = t[k]
    t[k] = nil
    let e = t[k]
    t[other] = nil
    return [a, b, c, d, e]
func same_text(t, a, b):
    # two equal strings that are different objects
    let x = a in t
    t[b] = 1
    let y = t[a]
    t[a] = 2
    return [x, y, t[b], len(t)]
for m in [3, 8, 9, 40, 1000]:
    let c = count(words(3000, m))
    let s = 0
    for k, v in c:
        s += v * len(k)
    print(m, len(c), s)
let s = 0
for i in range(300):
    s += memo(40, {}) % 1000
print(s)
let small = {"a": 1}
let big = {}
for i in range(50):
    big["k" .. i] = i
    big[i] = -i
for r in range(200):
    let p = gap(small, "x", "y")
    let q = gap(big, "x", "y")
    let u = gap(big, 1000, 1001)
    let v = gap(small, 1000, 1001)
    if r % 99 == 0:
        print(p, q, u, v, len(small), len(big))
for r in range(200):
    let t = {}
    for i in range(r % 20):
        t[i .. "z"] = i
    let n = "q" .. r
    let z = same_text(t, n .. "!", n .. "!")
    if r % 50 == 7:
        print(z)
