# `if cond: x += k` and friends built without a branch: integer, float, string conditions, overflow, both directions
func count(a, n):
    let c = 0
    let d = 100
    let e = 0
    for i in range(n):
        if a[i % 17] > 3:
            c += 1
        if a[i % 13] == 2:
            d -= i
        if i % 5 != 0:
            e += c + 1
            d += 2
    return [c, d, e]
func floats(n):
    let s = 0.0
    let k = 0
    for i in range(n):
        if i % 3 == 0:
            s += 0.5
        if i % 7 == 1:
            k += 1
        if s > 100.0:
            k += 2
    return [s, k]
func strs(a, n):
    let s = 0
    let q = 0
    for i in range(n):
        if a[i % 7] == "cat":
            s += 1
        if a[i % 7] == a[(i + 1) % 7]:
            s += 2
        if a[i % 5] != "dog" .. "gy":
            q += 1
    return [s, q]
func over(start, n):
    let x = start
    let y = 0
    for i in range(n):
        if i % 100 == 99:
            x += 1
        if i < 0:
            x += 9000000000000000000
        y += 1
    return [x, y]
func self_add(n):
    let x = 1
    for i in range(n):
        if i % 64 == 0:
            x += x
        if x > 1000000:
            x -= 999999
    return x
func neg(n):
    let x = 5
    let k = -3
    for i in range(n):
        if (i & 3) == 0:
            x += k
        if (i & 7) == 0:
            x -= k
    return x
let a = [i * 7 % 9 for i in range(17)]
let w = ["cat", "dog", "do" .. "ggy", "", "cat", "c" .. "at", "bird"]
print(count(a, 4000), floats(4000), strs(w, 4000))
print(self_add(4000), neg(4000), over(0, 4000))
try:
    print(over(9223372036854775800, 4000))
catch e:
    print(e.kind)
let big = "x".repeat(40)
print(strs([big, "x".repeat(40), "x".repeat(39) .. "y", big, "cat", big, "z"], 4000))
