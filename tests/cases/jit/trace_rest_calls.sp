# functions with a rest parameter, spread calls and callees with loops of their own inside hot loops
func count(...xs):
    return len(xs)
func first(a, ...xs):
    return a * 10 + (xs[0] if len(xs) > 0 else 7)
func third(...xs):
    return xs[2] - xs[0]
func forward(f, ...xs):
    return f(...xs)
func total(...xs):
    let s = 0
    for x in xs:
        s += x
    return s
func keep(...xs):
    return xs
func fold(f, ...xs):
    let s = 1
    for i in range(3):
        s = s * 2 + f(i, ...xs)
    return s
class Bus:
    let subs
    func init(self):
        self.subs = {}
    func on(self, name, f):
        if name not in self.subs:
            self.subs[name] = []
        self.subs[name].append(f)
    func emit(self, name, ...args):
        for f in self.subs[name]:
            f(...args)

func run(n):
    let s = 0
    for i in range(n):
        s += count(i, 1, 2) + count() + first(i % 7) + first(i % 5, i % 3, 2) + third(1, i, 4)
        s = s % 1000003
    print("direct", s)
    s = 0
    for i in range(n):
        s = (s + forward(first, i % 11, 3) + forward((a, b) => a - b, i, 5) + forward(count, 1, i, 2, 3)) % 1000003
    print("forward", s)
    s = 0
    for i in range(n):
        s = (s + total(1, i, 3) + total() + total(i)) % 1000003
    print("total", s)
    let last = nil
    for i in range(n):
        last = keep(i, i + 1)
    print("keep", last)
    s = 0
    for i in range(n):
        s = (s + fold((a, b, c) => a * b + c, i % 9, 2)) % 1000003
    print("fold", s)
    s = 0.5
    for i in range(n):
        if i == n - 5:
            s = s + first(2.5, i)
        s = s + (first(i * 0.5) if i % 9 == 0 else first(i % 4, 0.25)) % 11.0
    print("types", s)
run(20000)

let bus = Bus()
let a = 0
let b = 0
func hit(x, y):
    a = (a + x * y) % 1000003
func hit2(x, y):
    b += x
func die():
    a -= 1
bus.on("hit", hit)
bus.on("hit", hit2)
bus.on("die", die)
for i in range(20000):
    bus.emit("hit", i % 10, 2)
    if i % 3 == 0:
        bus.emit("die")
    if i == 15000:
        bus.on("hit", (x, y) => hit2(y, x))
print(a, b)

# wrong numbers of arguments are still errors
func two(p, q, ...xs):
    return p + q + len(xs)
func bad(n):
    let s = 0
    for i in range(n):
        let xs = [i, 1, 2] if i < n - 1 else [i]
        s += two(...xs)
    return s
try:
    print(bad(5000))
catch e:
    print(e.message)
