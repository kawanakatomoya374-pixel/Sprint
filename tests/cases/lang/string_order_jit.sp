# string ordering comparisons in hot loops
func cmp4(a, b, n):
    let r = [0, 0, 0, 0]
    for i in range(n):
        if a < b:
            r[0] += 1
        if a <= b:
            r[1] += 1
        if a > b:
            r[2] += 1
        if a >= b:
            r[3] += 1
    return r
print(cmp4("apple", "banana", 3000))
print(cmp4("banana", "apple", 3000))
print(cmp4("same", "same", 3000))
print(cmp4("", "a", 3000))
print(cmp4("ab", "abc", 3000))
print(cmp4("abc", "ab", 3000))
print(cmp4("é", "z", 3000))
print(cmp4("Z", "a", 3000))

func lit(a, n):
    let c = 0
    for i in range(n):
        if a < "m":
            c += 1
        if "m" <= a:
            c += 10
        let v = a > "m"
        if v:
            c += 100
    return c
print(lit("a", 3000), lit("z", 3000), lit("m", 3000))

func srt(xs):
    let n = len(xs)
    for i in range(n):
        for j in range(n - 1 - i):
            if xs[j] > xs[j + 1]:
                let t = xs[j]
                xs[j] = xs[j + 1]
                xs[j + 1] = t
    return xs
print(srt(["pear", "fig", "apple", "kiwi", "banana", "cherry", "date", "grape", "lemon", "mango", "nectarine", "orange"]))

func bad(a, b, n):
    let c = 0
    for i in range(n):
        if a < b:
            c += 1
    return c
print(bad("a", "b", 3000))
try:
    print(bad("a", 1, 3000))
catch e:
    print("error:", e.message)

func eqs(a, b, n):
    let e = 0
    let ne = 0
    for i in range(n):
        if a == b:
            e += 1
        if a != b:
            ne += 1
    return [e, ne]
let built = "hel" .. "lo"
print(eqs("hello", built, 3000), eqs("hello", "hellp", 3000), eqs("hello", "hell", 3000), eqs("", "", 3000))
let longa = "x".repeat(100) .. "a"
let longb = "x".repeat(100) .. "b"
print(eqs(longa, longb, 3000), eqs(longa, "x".repeat(100) .. "a", 3000))
