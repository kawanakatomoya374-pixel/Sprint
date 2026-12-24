# compiled functions whose calls return a type the first compilation did not guess, array literals of one type, appends that grow or change an array
class V:
    let x = 0.0
    let y = 0.0
    func init(self, x, y):
        self.x = x
        self.y = y
    func dot(self, o):
        return self.x * o.x + self.y * o.y
    func big(self):
        return self.x > 100.0
func norm(v, w):
    let a = v.dot(w) * 2.0
    if v.big():
        return a - v.dot(v)
    return a + v.dot(v)
let vs = []
for i in range(300):
    vs.append(V(i * 0.5, i * 0.25))
let t = 0.0
for r in range(20):
    for i in range(299):
        t += norm(vs[i], vs[i + 1])
print(t)
# the same function returns ints later
func pick(k, i):
    if k == 0:
        return i
    if k == 1:
        return i * 0.5
    return i % 2 == 0
func use(k, i):
    let v = pick(k, i)
    if v == true or v == false:
        return 1
    return v + 1
for k in [0, 1, 2, 0, 1]:
    let s = 0
    for i in range(500):
        s += use(k, i)
    print(k, s)
# a callback that changes the type while an outer activation of the same function runs
func rec(n, k):
    let s = 0
    for i in range(60):
        s += pick(k, i) if k < 2 else 1
    if n > 0:
        for x in [1, 2].map(func(q): rec(n - 1, (k + q) % 2)):
            s += x
    return s
let z = 0
for i in range(12):
    z += rec(4, i % 2)
print(z)
func slide(b, n):
    let out = [0, 0, 0, 0]
    let f = [0.5, 1.5]
    let m = [0, 1.5]
    let e = []
    for i in range(4):
        out[i] = b[i] + n
        f[i % 2] = f[i % 2] + 1.0
        m[i % 2] = i
        e.append(b[i])
    e.append("s")
    e.append(1.5)
    if n == 777:
        out[1] = "x"
        f[0] = 3
    return [out, f, m, e]
let last = nil
for i in range(1000):
    last = slide([1, 2, 3, 4], i)
    if i == 777 or i == 5:
        print(last)
print(last)
func grow(n, v):
    let a = []
    for i in range(n):
        a.append(v)
        a.append(1)
    return a
for v in [1, 2.5, true, "s", nil, [1]]:
    let q = nil
    for i in range(80):
        q = grow(9, v)
    print(len(q), q)
