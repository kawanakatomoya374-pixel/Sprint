# values a trace has no number for (nil from an absent key, strings, builtin functions) keep their identity wherever they go
func run(name, f):
    try:
        print(name, f())
    catch e:
        print(name, e)
let t = {}
for i in range(500):
    t[i] = i
let m = {"a": 1}
func a1():
    let c = 0
    for i in range(3000):
        if t[i + 1000] == 0:
            c = c + 1
    return c
func a2():
    let c = 0
    for i in range(3000):
        if t[i + 1000]:
            c = c + 1
    return c
func a3():
    let c = 0
    for i in range(3000):
        if not t[i + 1000]:
            c = c + 1
    return c
func a4():
    let c = 0
    let last = 1
    for i in range(3000):
        let k = "abc"
        if i == 2000:
            last = k
        c = c + 1
    return last
func a5():
    let o = [1, 2]
    for i in range(3000):
        o[0] = "a"
    return o
func a6():
    let o = [1, 2]
    for i in range(3000):
        o[i % 2] = len
    return o
func a7():
    let o = []
    for i in range(3000):
        o.append(t[i + 1000])
    return o[2999]
func pick(x, y):
    if x == nil:
        return y
    return x
func a8():
    let s = 0
    for i in range(3000):
        s = s + pick(t[i * 2], 1)
    return s
func a9():
    let s = 0
    for i in range(3000):
        let q = pick(nil, t[i + 1000])
        if q == nil:
            s = s + 1
        if q == 0:
            s = s + 100
    return s
class C:
    let v = 1
    func init(self, v):
        self.v = v
func b1():
    let c = C(1)
    for i in range(3000):
        c.v = t[i + 1000]
    return c.v
func b2():
    let c = C(1)
    for i in range(3000):
        c = C(t[i + 1000])
    return c.v
func b3():
    let x = 1
    for i in range(3000):
        x = "a" == t[i + 1000]
    return x
func b4():
    let x = 1
    for i in range(3000):
        let y = t[i + 1000]
        x = 7 if y == nil else y
        if i == 2999:
            x = y
    return x
func b5():
    let s = 0
    for i in range(3000):
        s = s + t[i + 1000]
    return s
func b6():
    let s = 0
    for i in range(3000):
        if t[i + 1000] != 0:
            s = s + 1
    return s
func b7():
    let x = 0
    let f = 0
    for i in range(3000):
        f = pick
        x = f(i, 1)
    return [x, f == pick]
func b8():
    let x = 0
    let u = {"a": 1}
    for i in range(3000):
        u["a"] = t[i + 1000]
    return u
func b9():
    let s = 0
    for i in range(3000):
        let q = (t[i + 1000] ?? t[i + 2000])
        s = s + (1 if q == nil else 5)
        if i > 2990 and q == 0:
            s = s + 1000
    return s
run("a1", a1)
run("a2", a2)
run("a3", a3)
run("a4", a4)
run("a5", a5)
run("a6", a6)
run("a7", a7)
run("a8", a8)
run("a9", a9)
run("b1", b1)
run("b2", b2)
run("b3", b3)
run("b4", b4)
run("b5", b5)
run("b6", b6)
run("b7", b7)
run("b8", b8)
run("b9", b9)
func f(t, n):
    let c = 0
    let v = 5
    for i in range(n):
        v = t[i + 100000]
        if v == nil:
            c = c + 1
    return [c, v]
func g(t, n):
    let c = 0
    let o = [1]
    for i in range(n):
        let v = t[i + 100000]
        if v == nil:
            c = c + 1
        o[0] = v
    return [c, o]
func h(t, n):
    let c = 0
    let last = 1
    for i in range(n):
        let v = t[i + 100000]
        if c == 1500:
            last = v
        if v == nil:
            c = c + 1
    return [c, last]
let u = {}
for i in range(500):
    u[i] = i
print(f(u, 3000), g(u, 3000), h(u, 3000))
