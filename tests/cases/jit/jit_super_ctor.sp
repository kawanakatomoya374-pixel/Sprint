# constructors that call super(...) are compiled (the "super called twice" guard exits to the interpreter)
class A:
    let a = 0
    func init(self, a):
        self.a = a
class B extends A:
    let b = 0
    override func init(self, a, b):
        super(a)
        self.b = b
class Bad extends A:
    override func init(self, a):
        super(a)
        super(a + 1)
let s = 0
for i in range(2000):
    let o = B(i, i + 1)
    s += o.a + o.b
print(s)
let caught = 0
for i in range(300):
    try:
        let o = Bad(i)
        s += o.a
    catch e:
        caught += 1
print(caught, s)
