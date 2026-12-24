# string equality, type() and `x in c` in compiled loops: the same object, equal strings built at run time, other types, all containers
func eq(xs, k):
    let n = 0
    for x in xs:
        if x == k:
            n += 1
        if k != x:
            n += 1000
        let b = x == "abc"
        if b:
            n += 1000000
    return n
func kinds(xs):
    let r = {}
    for x in xs:
        let t = type(x)
        if t == "int":
            r.i = (r.i ?? 0) + 1
        elif t == "string":
            r.s = (r.s ?? 0) + 1
        elif t != "nil":
            r[t] = (r[t] ?? 0) + 1
        elif x == nil:
            r.n = (r.n ?? 0) + 1
    return r
func member(xs, c):
    let n = 0
    for x in xs:
        if x in c:
            n += 1
        if not (x in c):
            n += 100
    return n
func tail(s, n):
    return s.slice(len(s) - n, len(s))

let long = "x" * 200
let mix = []
for i in range(400):
    mix.append(["abc", "ab" .. "c", tail("zzabc", 3), "abd", "", long .. "a", 1, 2.5, nil, true, [1], {k: 1}, tail("éa", 1)][i % 13])
let strs = [["abc", "ab" .. "c", tail("12abc", 3), "a" .. i, long .. i % 3][i % 5] for i in range(2000)]
for k in ["abc", "a" .. "bc", "", long .. "a", 1, nil, "a1", long .. "1"]:
    print(eq(mix, k), eq(strs, k))
print(kinds(mix))
print(kinds(strs))
print(member([i % 7 for i in range(500)], [1, 2, 3]))
print(member([i % 7 for i in range(500)], [1, "2", 3.0]))
print(member([i % 7 for i in range(500)], [1.0, 2.0]))
print(member([i % 7 for i in range(500)], {1: 0, 3: 0}))
print(member([i % 7 for i in range(500)], range(2, 5)))
print(member([i % 7 for i in range(500)], []))
print(member(strs, "xabcx"))
print(member(strs, ""))
print(member(strs, {abc: nil, a3: 1}))
print(member(strs, ["abc", "a8"]))
print(member([["", "a", "é"][i % 3] for i in range(300)], "caé"))
print(member([[true, false, nil][i % 3] for i in range(300)], [true, nil]))
try:
    print(member(strs, 5))
catch e:
    print(e)
try:
    print(member([1 for i in range(100)], "abc"))
catch e:
    print(e)
