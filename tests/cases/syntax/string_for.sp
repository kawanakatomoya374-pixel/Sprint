for c in "aé😀":
    print(c)
let xs = [c for c in "ab"]
print(xs)
func f(s):
    let t = 0
    for c in s:
        t += c
    return t
let r = 0
for i in range(3000):
    r += f("abc")
print(r)
