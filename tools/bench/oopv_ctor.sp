class A:
    let a = 0
    func init(self, a):
        self.a = a
class B extends A:
    let b = 0
    override func init(self, a, b):
        super(a)
        self.b = b
class C extends B:
    let c = 0
    override func init(self, a, b, c):
        super(a, b)
        self.c = c
let keep = []
for i in range(1000):
    keep.append(C(i, i + 1, i + 2))
let s = 0
for r in range(1500):
    for i in range(1000):
        let o = C(i, r, i + r)
        s = (s + o.a + o.b + o.c) % 1000003
print(s)
