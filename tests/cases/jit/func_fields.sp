func make(step):
    let n = 0
    return {inc: func(): n := n + step, add: func(x, y): n := n + x * y, get: func(): n}
class H:
    let f = nil
    let k = 0
    func init(self, f, k):
        self.f = f
        self.k = k
func run():
    let cs = [make(i + 1) for i in range(8)]
    for i in range(30000):
        cs[i % 8].inc()
        cs[(i + 3) % 8].add(i, 2)
    let s = 0
    for c in cs:
        s += c.get()
    print(s)
    let hs = [H(x => x * 2, 3), H(x => x + 100, 4)]
    let t = 0
    for i in range(30000):
        t += hs[i % 2].f(i)
    print(t)
    let one = make(7)
    for i in range(30000):
        one.add(i, i % 3)
        if i == 20000:
            one.inc = func(): 0
            one.add = func(a, b): t := t + a - b
    print(one.get(), t)
    let z = 0
    let ops = {plus: func(a, b): a + b, minus: func(a, b): a - b}
    for i in range(30000):
        z = ops.plus(z, i) if i % 3 != 0 else ops.minus(z, i)
    print(z)
run()
