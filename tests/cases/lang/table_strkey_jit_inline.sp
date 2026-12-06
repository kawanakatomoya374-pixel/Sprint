# string-key reads in hot loops: the compiled code guards the entry it saw; every mutation below must still be seen
func run(t, n):
    let acc = 0
    for i in range(n):
        acc += t["b"] + t["c"]
    return acc
func run1(t, n):
    let acc = 0
    for i in range(n):
        let v = t["b"]
        if v == nil:
            acc += 1000
        else:
            acc += v
    return acc

let t = {"a": 1, "b": 2, "c": 3}
print(run(t, 3000))
let u = {"c": 30, "b": 20}          # other positions
print(run(u, 3000))
let w = {"x": 0, "y": 0, "z": 0, "b": 5, "c": 6}
print(run(w, 3000))
t["b"] = 10
print(run(t, 3000))
print(run1(t, 3000))
t["b"] = nil                         # deleted: reads give nil
print(run1(t, 3000))
t["b"] = 7
print(run1(t, 3000))
let g = {}
for k in range(100):
    g["k" .. to_string(k)] = k
g["b"] = 4
g["c"] = 5
print(run(g, 3000))                  # indexed table
for k in range(100):
    g["k" .. to_string(k)] = nil
print(run(g, 3000))
let f = {"b": 1.5, "c": 2}
print(run(f, 3000))                  # float / int mix
let s = {"b": "x", "c": "y"}
let r = 0
for i in range(3000):
    if s["b"] == "x":
        r += 1
print(r)
