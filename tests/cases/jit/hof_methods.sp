# array.each/map/filter/any/all/find/reduce run as Sprint code; results and errors must match the native versions
let a = [3, 1, 4, 1, 5, 9, 2, 6]
print(a.map(func(x): x * x))
print(a.filter(func(x): x % 2 == 1))
print(a.reduce(func(acc, x): acc + x, 0))
print(a.any(func(x): x > 8), a.any(func(x): x > 9))
print(a.all(func(x): x > 0), a.all(func(x): x > 1))
print(a.find(func(x): x > 4), a.find(func(x): x > 100))
let seen = []
a.each(func(x): seen.append(x + 1))
print(seen)
class P:
    let v = 0
    func init(self, v):
        self.v = v
print(a.map(P).map(func(p): p.v))
print([].map(func(x): x), [].reduce(func(a, b): a + b, 7))
# the callback grows the array: the loop sees the new length like `for`
let g = [1, 2, 3]
let n = 0
func grow(x):
    if n < 3:
        g.append(x * 10)
    n += 1
g.each(grow)
print(g, n)
try:
    a.map(func(x): 1 / (x - 4))
catch e:
    print(e.kind)
try:
    a.map(5)
catch e:
    print(e.kind, e.message)
try:
    a.reduce(func(x): x, 0)
catch e:
    print(e.kind)
let words = ["a", "bb", "ccc"]
print(words.map(func(w): len(w)), words.filter(func(w): len(w) > 1))
let nested = [[1, 2], [3], []]
print(nested.map(func(r): r.reduce(func(s, x): s + x, 0)))
func inner(xs):
    return xs.map(func(x): x + 1)
let t = 0
for i in range(300):
    t += inner([i, i + 1]).reduce(func(s, x): s + x, 0)
print(t)
