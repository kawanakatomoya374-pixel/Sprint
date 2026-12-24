# operator methods inside hot loops: they run as ordinary calls and are inlined into traces
class V:
    let x
    let y
    func init(self, x, y):
        self.x = x
        self.y = y
    func __add(self, o):
        return V(self.x + o.x, self.y + o.y)
    func __sub(self, o):
        return V(self.x - o.x, self.y - o.y)
    func __mul(self, k):
        return V(self.x * k, self.y * k)
    func __rmul(self, k):
        return V(self.x * k + 1, self.y * k + 1)
    func __mod(self, k):
        return self.x % k
class W:
    let x
    func init(self, x):
        self.x = x
    func __add(self, o):
        return W(self.x + 2 * o.x)
class Bad:
    let n
    func init(self, n):
        self.n = n
    func __add(self, o):
        return 100 // (self.n - o)
class Deep:
    let n
    func init(self, n):
        self.n = n
    func __add(self, o):
        if o == 0:
            return self.n
        return self + (o - 1)

func accum(n):
    let a = V(0, 0)
    let d = V(1, 2)
    for i in range(n):
        a = a + d
    return [a.x, a.y]
func mixed(n):
    let a = V(0, 0)
    let s = 0
    for i in range(n):
        a = (a + V(i, 1)) - V(1, i)
        a = a * 1
        s += a % 7
    return [a.x, a.y, s]
func reflected(n):
    let s = 0
    let v = V(1, 2)
    for i in range(n):
        s += (i * v).x
    return s
func poly(n):
    let xs = [V(1, 2), W(3)]
    let s = 0
    for i in range(n):
        let q = xs[i % 2]
        s += (q + q).x
    return s
func change(n):     # the class of the accumulator changes while the loop is hot
    let a = V(0, 0)
    let b = V(1, 1)
    for i in range(n):
        if i == n // 2:
            a = W(a.x)
            b = W(1)
        a = a + b
    return a.x
func overflow(n):
    let a = V(9223372036854775000, 0)
    let d = V(1, 0)
    let i = 0
    try:
        while i < n:
            a = a + d
            i += 1
    catch e:
        return [i, a.x, e.message]
    return "no overflow"
func fails():
    let b = Bad(2000)
    let s = 0
    for i in range(3000):
        s += b + i
    return s

print(accum(5000))
print(mixed(5000))
print(reflected(3000))
print(poly(5000))
print(change(5000))
print(overflow(3000))
print(Deep(7) + 50)
try:
    fails()
catch e:
    print(e)
    for line in e.trace.trim().split("\n"):
        print(line.trim().split("/").pop())
