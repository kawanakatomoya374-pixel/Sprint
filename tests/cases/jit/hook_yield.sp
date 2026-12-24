# hooks run as ordinary frames: they may yield
import coroutine
class A:
    let n = 0
    func __index(self, i):
        yield i
        return i * 2
    func __setindex(self, i, v):
        yield "set"
        self.n = v
    func __add(self, o):
        yield "add"
        return 5
func g():
    let a = A()
    let r = a[3]
    a[1] = 7
    let q = a + 1
    yield [r, a.n, q]
for x in coroutine.create(g):
    print(x)
let k = 0
for r in range(300):
    for x in coroutine.create(g):
        if type(x) == "int":
            k += x
print(k)
