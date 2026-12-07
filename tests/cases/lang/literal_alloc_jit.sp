let s = 0
let last = nil
for i in range(0, 3000):
    let t = {"a": i, "b": 2}
    let d = {"k": 1, "k": i}
    let n = {"x": nil, "y": i}
    let m = {1: i, 2: 5, 1: 7}
    let a = [i, i, i]
    let f = [1.5, 2.5]
    let b = [true, false, true]
    let mix = [i, "s", 2.5, nil]
    let st = ["p", "q"]
    s += t["a"] + t["b"] + d["k"] + len(n) + m[1] + a[2] + len(f) + len(b) + len(mix) + len(st)
    last = [t, d, n, m, a, f, b, mix, st]
print(s)
print(last)
