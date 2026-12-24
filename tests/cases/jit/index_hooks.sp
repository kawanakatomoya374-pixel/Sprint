# index and operator hooks as frames: values, order, errors, defaults, dropped results, recursion, coroutines
import coroutine
class Vec:
    let d = []
    let log = 0
    func init(self, n):
        self.d = [0 for i in range(n)]
    func __index(self, i):
        return self.d[i]
    func __setindex(self, i, v):
        self.d[i] = v
        return 12345
    func __len(self):
        return len(self.d)
class Chk:
    let m = {}
    func __index(self, k):
        if self.m[k] == nil:
            throw error("NoKey", "no key {k}")
        return self.m[k]
    func __setindex(self, k, v):
        if v == nil:
            throw error("NilValue", "nil for {k}")
        self.m[k] = v
class Def:
    func __index(self, k, extra = 5):
        return k + extra
class Bad:
    func __index(self):
        return 1
    func __setindex(self, a):
        return 2
class Deep:
    let next = nil
    let v = 0
    func init(self, v, next):
        self.v = v
        self.next = next
    func __index(self, i):
        return self.v if i == 0 else self.next[i - 1]
class Plain:
    let x = 1
class Sub extends Vec:
    override func __index(self, i):
        return super.__index(i) + 1000
class Fib:
    func __index(self, n):
        if n < 2:
            return n
        return self[n - 1] + self[n - 2]
func sum(v, n):
    let s = 0
    for i in range(n):
        s += v[i]
    return s
func fill(v, n):
    for i in range(n):
        v[i] = i * i % 101
func swap(v, a, b):
    let t = v[a]
    v[a] = v[b]
    v[b] = t
func gen(v, n):
    for i in range(n):
        yield v[i]
func run():
    let v = Vec(50)
    let w = Sub(50)
    for r in range(300):
        fill(v, 50)
        fill(w, 50)
        swap(v, 3, r % 50)
        v[r % 50] += 1
        v[7] = r
    print(sum(v, 50), sum(w, 50), len(v))
    let c = Chk()
    let hits = 0
    let errs = 0
    for i in range(500):
        try:
            c[i % 7] = nil if i % 5 == 0 else i
        catch e:
            errs += 1 if e.kind == "NoKey" else 100
        try:
            hits += c[(i * 3) % 11]
        catch e:
            errs += 1 if e.kind == "NoKey" else 100
    print(hits, errs)
    let d = Def()
    let t = 0
    for i in range(300):
        t += d[i]
    print(t)
    let b = Bad()
    for i in range(3):
        try:
            b[1] = 2
        catch e:
            print(e.kind, e.message)
        try:
            print(b[1])
        catch e:
            print(e.kind, e.message)
        try:
            print(Plain()[0])
        catch e:
            print(e.kind, e.message)
        try:
            Plain()[0] = 1
        catch e:
            print(e.kind, e.message)
    let deep = nil
    for i in range(40):
        deep = Deep(i, deep)
    let q = 0
    for i in range(400):
        q += deep[i % 40]
    print(q)
    print(Fib()[18])
    let g = 0
    for x in coroutine.create(func(): gen(v, 50)):
        g += x
    print(g)
    try:
        print(v[50])
    catch e:
        print(e.kind, e.message)
    let mixed = [v, w, [5, 6, 7], {0: 1, 1: 2}, "abc"]
    let m = 0
    for i in range(1000):
        m += mixed[i % 5][i % 2]
    print(m)
run()
