# three-level inheritance with super calls
class A:
    let v = 0
    func init(self, v):
        self.v = v
    func score(self, k):
        return self.v + k
class B extends A:
    override func score(self, k):
        return super.score(k) * 2 % 1009
class C extends B:
    override func score(self, k):
        return super.score(k) + 1
func run():
    let objs = [C(i) for i in range(10)]
    let s = 0
    for r in range(600000):
        for o in objs:
            s += o.score(r)
    print(s)
run()
