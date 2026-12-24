# traces over tables with names for keys: reads, writes, calls; keys that move, vanish or change type under a compiled loop
func inc(x):
    return x + 1
func dbl(x):
    return x * 2
func reads(p, n):
    let s = 0
    for i in range(n):
        s = s + (p["x"] ?? 100) + p["y"]
    return s
func writes(p, n):
    for i in range(n):
        p["x"] = p["x"] + p["v"] * 0.5
        p["n"] = i
    return [p["x"], p["n"]]
func calls(p, n):
    let s = 0
    for i in range(n):
        s = p["f"](s) % 1000
    return s
let p = {"x": 1, "y": 2, "v": 3, "n": 0, "f": inc}
print(reads(p, 2000), writes(p, 2000), calls(p, 2000))
# another order of the keys, another type, a big table
let q = {"f": dbl, "n": 0, "v": 0.5, "y": 1.5, "x": 7}
print(reads(q, 2000), writes(q, 2000), calls(q, 2000))
let big = {}
for i in range(50):
    big[f"k{i}"] = i
for k in ["x", "y", "v", "n", "f"]:
    big[k] = p[k]
print(reads(big, 2000), writes(big, 2000), calls(big, 2000))
p["x"] = nil
print(reads(p, 2000))
p["x"] = "s"
try:
    print(reads(p, 10))
catch e:
    print(e)
# the same table under two names: a write through one is seen through the other
func alias(a, b, n):
    let s = 0
    for i in range(n):
        a["x"] = i
        s = s + b["x"]
        b["x"] = s % 7
        s = s + a["x"]
    return s
let t = {"x": 1}
print(alias(t, t, 2000), alias(t, {"x": 5}, 2000), t["x"])
# changes in the middle of the loop
func change(t, n, what):
    let s = 0
    for i in range(n):
        s = s + (t["a"] ?? 1000)
        if i == n // 2:
            if what == 0:
                t["a"] = nil
            elif what == 1:
                t["a"] = 0.25
            elif what == 2:
                t["new"] = 1
            else:
                t["f"] = dbl
        s = t["f"](s) % 100000
    return s
for w in range(4):
    print(change({"z": 1, "a": 3, "f": inc}, 3000, w))
# objects made of tables, in a table with consecutive keys
let ps = {}
for i in range(1, 101):
    ps[i] = {"x": i * 1.0, "v": 1, "on": i % 2 == 0}
func move(n):
    let c = 0
    for k in range(n):
        for i in range(1, 101):
            let o = ps[i]
            o["x"] = o["x"] + o["v"] * 0.5
            if o["on"]:
                c = c + 1
    return c
print(move(100), ps[1]["x"], ps[100]["x"])
ps[50] = {"v": 2, "x": 1, "on": true}
ps[60] = p
p["x"] = 1
p["on"] = false
print(move(100), ps[1]["x"], ps[50]["x"], ps[60]["x"])
let fl = {}
for i in range(200):
    fl[i] = i * 0.5
func fsum(n):
    let s = 0.0
    for k in range(n):
        for i in range(200):
            s = s + fl[i]
    return s
print(fsum(50))
fl[100] = 3
print(fsum(50))
