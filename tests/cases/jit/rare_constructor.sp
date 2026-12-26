# functions that run often and make an object now and then: the place of the constructor is left to the interpreter, the rest is compiled
class Base:
    let tag = 0
class Font extends Base:
    let size = 0
    let cache = {}
    func init(self, size, style = "plain", list = [1, 2]):
        self.size = size
        self.cache = {}
        self.tag = len(list) + len(style)
class Odd:
    let made = 0
    func init(self, ...a):
        if len(a) > 1:
            throw error("two")
        self.made = len(a)
let pen = nil
let made = 0
func font():
    pen ??= Font(12)
    return pen
func pick(i, n):
    return i * 2 + (Font(n, "ab").tag if i % n == 0 else font().size) + i
func cached(key):
    let c = font().cache
    let v = c[key]
    if v != nil:
        return v
    v = [key, Odd(key).made, Odd()]
    made += 1
    c[key] = v
    return v
func risky(i):
    try:
        if i % 997 == 0:
            return Odd(1, 2)
        return i
    catch e:
        return -1
func drive(n):
    let s = 0
    for i in range(1, n):
        s += pick(i, 700) + font().tag + cached(i % 7)[0] + cached("k" .. i % 3)[1]
        let r = risky(i)
        s += r
        if i % 1500 == 0:
            pen = nil
    return s
print(drive(6000), made)
pen = Font(3)
print(drive(9000), made, font().size)
# the constructor gets hot later on
func later(i, k):
    let o = Font(i, "x") if i % k == 0 else nil
    return o.size + o.tag if o != nil else 1
let t = 0
for i in range(5000):
    t += later(i, 1000)
print(t)
for i in range(5000):
    t += later(i, 1)
print(t)
