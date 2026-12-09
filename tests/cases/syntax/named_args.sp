func f(a, b = 2, c = 3):
    return [a, b, c]
print(f(1), f(1, c = 10), f(b = 1, a = 5), f(a = 1, b = 9, c = 8), f(7, b = 0))
class A:
    let v = 0
    func init(self, x, y = 10):
        self.v = x + y
    func m(self, p, q = 1):
        return self.v * p + q
let o = A(y = 1, x = 2)
print(o.v, o.m(q = 5, p = 2), o.m(3, q = 0))
let lam = (u, w = 7) => u - w
print(lam(w = 1, u = 10))
func g(a, b, c = 1):
    return a + b + c
try:
    g(1, c = 2)
catch e:
    print(e.message)
try:
    g(1, 2, z = 3)
catch e:
    print(e.message)
try:
    g(1, 2, a = 3)
catch e:
    print(e.message)
func h(a, b = [], c = 3):
    return c
try:
    h(1, c = 2)
catch e:
    print(e.message)
let r = f(c = 4, a = f(a = 1)[0] + 1)
print(r)
