# o.m(a, k = v): laid out at compile time when this module's classes agree on m, with $ncall as the way out
import coroutine
class Box:
    let t = 0
    func put(self, a, b = 2, c = -3, d = "x", e = 1.5, f = nil, g = true):
        self.t += a + b + c
        return [a, b, c, d, e, f, g]
    func add(self, a, b = 10):
        self.t += a * b
    func expr_default(self, a, b = [], c = 3):
        return [a, b, c]
    func boom(self, a, b = 1):
        return a + b + nil
class Sub extends Box:
    let u = 1
class Other extends Box:            # an override with the same parameters: the layout still fits
    override func add(self, a, b = 10):
        self.t -= a * b

func loop(x, n):
    for i in range(n):
        x.put(i % 4, c = 5)
        x.add(1, b = i)
        x.add(a = 2)
    return x.t
print(loop(Box(), 500), loop(Sub(), 500), loop(Other(), 500))
let mixed = [Box(), Other(), Sub()]
for i in range(600):
    mixed[i % 3].add(i, b = 2)
print(mixed[0].t, mixed[1].t, mixed[2].t)
print(Box().put(1, g = 7), Box().put(1, c = 5), Box().put(a = 1, e = 2))
print(Box().put(c = 1, a = 2))
print(Box().expr_default(1, b = 4), Box().expr_default(a = 1))

# receivers the layout does not fit
let tab = {add: (b, a = 7) => [a, b], put: 5}
print(tab.add(1, a = 2), tab.add(a = 2, b = 3))
func try_it(f):
    try:
        print(f())
    catch e:
        print(e.kind, e.message)
try_it(() => tab.add(1, b = 2))
try_it(() => tab.put(1, c = 2))
try_it(() => [1].add(1, b = 2))
try_it(() => nil.add(1, b = 2))
try_it(() => Box().add(1, z = 2))
try_it(() => Box().add(b = 2))
try_it(() => Box().add(1, a = 2))
try_it(() => Box().expr_default(1, c = 2))
try_it(() => Box().boom(1, b = 2))

# the same names, other places, met by the same call after it was compiled
func hot(xs):
    let s = 0
    for x in xs:
        s += len(x.pick(1, q = 5, r = 6))
    return s
class P:
    func pick(self, p, q = 1, r = 2, s = 3):
        return [p, q, r, s]
let ps = []
for i in range(300):
    ps.append(P())
print(hot(ps))
ps.append({pick: (r, q, z = 1) => [r, q]})
try_it(() => hot(ps))
ps.pop()
ps.append({pick: (z, r, q) => [z, r]})
print(hot(ps))
# order of evaluation
func say(v):
    print("eval", v)
    return v
print(P().pick(say(1), q = say(2), s = say(4)))
# nested, and in a coroutine
print(P().pick(P().pick(1, r = 9), q = P().pick(2, s = 8)))
class Y:
    func gen(self, a, b = 1, c = 2):
        yield a + b + c
func body():
    Y().gen(1, c = 10)
for v in coroutine.create(body):
    print(v)
# left-out literal defaults inside a trace (int, float, bool), in methods and functions, with an exit in the callee
func lit(a, b = 3, f = 0.5, g = true):
    if g and a % 97 == 96:
        return a * f
    return a * b
class L:
    let n = 0
    func up(self, a, b = 2, on = true, k = 0.25):
        if a == 777:
            self.n += k
        if on:
            self.n += a * b
func tr(n):
    let o = L()
    let s = 0
    for i in range(n):
        s += lit(i)
        o.up(i)
        o.up(i, on = false)
        o.up(i, k = 2.0)
    return [s, o.n]
print(tr(3000))
func strd(a, tag = "t", b = 1):
    return a + b + len(tag)
func trs(n):
    let s = 0
    for i in range(n):
        s += strd(i) + strd(i, b = 4)
    return s
print(trs(2000))
class Num:
    let n = 0
    let f = 0.0
    func a(self, x, k = 2, z = 0.5):
        self.n += x * k
        self.f += z
    func b(self, x, neg = -1, t = "é", on = true):
        self.n += x * neg
func num(n):
    let o = Num()
    for i in range(n):
        o.a(i)
        o.a(i, z = 0.25)
        o.b(i, on = false)
    return [o.n, o.f]
print(num(5000))
