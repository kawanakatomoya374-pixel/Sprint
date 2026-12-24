# visitor pattern over an expression tree
class Num:
    let v = 0
    func init(self, v):
        self.v = v
    func accept(self, vis):
        return vis.num(self)
class Add:
    let a = nil
    let b = nil
    func init(self, a, b):
        self.a = a
        self.b = b
    func accept(self, vis):
        return vis.add(self)
class Mul:
    let a = nil
    let b = nil
    func init(self, a, b):
        self.a = a
        self.b = b
    func accept(self, vis):
        return vis.mul(self)
class Eval:
    func num(self, n):
        return n.v
    func add(self, n):
        return (n.a.accept(self) + n.b.accept(self)) % 10007
    func mul(self, n):
        return n.a.accept(self) * n.b.accept(self) % 10007
class Depth:
    func num(self, n):
        return 1
    func add(self, n):
        let a = n.a.accept(self)
        let b = n.b.accept(self)
        return (a if a > b else b) + 1
    func mul(self, n):
        return self.add(n)
func build(d, k):
    if d == 0:
        return Num(k)
    if (d + k) % 2 == 0:
        return Add(build(d - 1, k + 1), build(d - 1, k + 2))
    return Mul(build(d - 1, k + 1), build(d - 1, k + 3))
func run():
    let t = build(10, 1)
    let e = Eval()
    let d = Depth()
    let s = 0
    for i in range(300):
        s += t.accept(e) + t.accept(d)
    print(s)
run()
