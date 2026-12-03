# a three-level constructor chain in a hot loop (the "super called twice" flag is an unset local read only for its truth), then a
# constructor that calls super twice inside the loop: the error comes from the interpreter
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
class D extends A:
    override func init(self, a):
        super(a)
        super(a + 1)
let s = 0
for r in range(300):
    for i in range(100):
        let o = C(i, r, i + r)
        s = (s + o.a + o.b + o.c) % 1000003
print(s)
let caught = 0
for i in range(400):
    try:
        let o = D(i) if i % 50 == 49 else C(i, 1, 2)
        s += o.a
    catch e:
        caught += 1
print(s, caught)
