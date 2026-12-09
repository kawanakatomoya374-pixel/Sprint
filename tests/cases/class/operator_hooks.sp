# operator hooks of instances: __index, __setindex, __len, __add ... and the reflected __radd ...
class V:
    let n = 0
    func init(self, n):
        self.n = n
    func __index(self, i):
        return self.n * 10 + i
    func __setindex(self, i, v):
        self.n = i + v
    func __add(self, o):
        return V(self.n + (o if type(o) == "int" else o.n))
    func __radd(self, o):
        return V(self.n + o + 100)
    func __sub(self, o):
        return V(self.n - o)
    func __mul(self, o):
        return V(self.n * o)
    func __len(self):
        return self.n
let a = V(3)
print(a[4])
a[1] = 5
print(a.n, len(a))
print(1, 2, (2 + a).n, (a + 2).n, (a + a).n, (a - 1).n, (a * 2).n)
class P:
    let x = 1
try:
    print(P()[0])
catch e:
    print(e.message)
try:
    print(P() + 1)
catch e:
    print(e.message)
