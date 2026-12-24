import coroutine
func y():
    yield 5
func g():
    defer y()
    return 1
func h():
    with q = {close: 1}:
        print(1)
let c = coroutine.create(g)
try:
    print(coroutine.resume(c))
catch e:
    print(e.kind, e.message)
try:
    h()
catch e:
    print(e.kind, e.message)
func r(n):
    defer print("r", n)
    if n > 0:
        return r(n - 1)
    return "end"
print(r(2))
func deep(n):
    defer len("")
    return 0 if n == 0 else 1 + deep(n - 1)
print(deep(900))
class K:
    let v = 0
    func init(self, v):
        self.v = v
        print("K", v)
func cl():
    defer K(3)
    print("body")
cl()
func bad1():
    defer len(1, 2, 3)
    print("no")
try:
    bad1()
catch e:
    print(e.kind, e.message)
func bad2():
    let s = "x"
    defer s.nothing()
    print("no")
try:
    bad2()
catch e:
    print(e.kind, e.message)
func e2():
    defer throw_(1)
    defer throw_(2)
    throw error("A", "first")
func throw_(n):
    throw error("B" .. n, "from defer")
try:
    e2()
catch e:
    print(e.kind, e.message, e.suppressed ?? "none")
func e3():
    for i in range(5):
        defer throw_(i)
        if i == 2:
            break
    return "x"
try:
    print(e3())
catch e:
    print(e.kind, e.message, e.suppressed ?? "none")
func t(x):
    try:
        try:
            return 10 // x
        catch e:
            return -1
    catch e2:
        return -2
print(t(0), t(5))
let total = 0
for i in range(20000):
    total += t(i % 3)
print(total)
func cap():
    let a = [1]
    defer a.append(4)
    let f = () => a
    a = [2]
    return f
print(cap()())
