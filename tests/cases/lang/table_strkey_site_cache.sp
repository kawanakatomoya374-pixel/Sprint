func get(t, k):
    return t[k]
func getb(t):
    return t["b"]
func setb(t, v):
    t["b"] = v

let t1 = {"a": 1, "b": 2, "c": 3}
let t2 = {"c": 30, "b": 20}
let t3 = {"b": 200}
print(getb(t1), getb(t2), getb(t3), getb(t1))
setb(t1, 5)
setb(t2, 6)
setb(t3, 7)
print(t1["b"], t2["b"], t3["b"])
# delete then reuse the position
t1["b"] = nil
print(getb(t1))
t1["b"] = 9
print(getb(t1), len(t1))
# absent key, then added
let t4 = {"x": 1}
print(getb(t4))
t4["b"] = 4
print(getb(t4))
setb(t4, 8)
print(getb(t4))
# growth rebuilds the entries
let big = {}
for i in range(40):
    big["k" .. to_string(i)] = i
big["b"] = 1
print(getb(big))
for i in range(40):
    big["k" .. to_string(i)] = nil
print(getb(big), big["k3"])
# varying keys at one site
let ks = ["a", "b", "c", "zz"]
let s = 0
for r in range(3):
    for k in ks:
        let v = get(t2, k)
        if v != nil:
            s += v
print(s)
# a value stored through the cache is seen by the collector
let holder = {"o": [1, 2, 3]}
for i in range(200):
    holder["o"] = [i, i + 1]
    let junk = [i, i, i, i]
print(holder["o"])
