class Vec:
    let d = []
    func init(self, n):
        self.d = [0 for i in range(n)]
    func __len(self):
        return len(self.d)
func run():
    let v = Vec(10)
    let s = 0
    for r in range(400):
        for i in range(1, len(v)):
            s += i
    print(s)
run()
class P:
    let x = 0
    func init(self, x):
        self.x = x
    func get(self, k = 3):
        return self.x + k
func opt(a, b = 2):
    return a + b
func run2():
    let p = P(10)
    for i in range(3):
        try:
            P(1, 2, 3)
        catch e:
            print(e.message)
        print(p.get())
        try:
            P(1, 2, 3)
        catch e:
            print(e.message)
        print(opt(i))
run2()
func two(a, b):
    return a
func g():
    defer two(1)
    throw error("First", "one")
func h(f):
    defer f(1)
    throw error("First", "one")
for i in range(3):
    try:
        g()
    catch e:
        print(e.kind, e.message)
    try:
        h(two)
    catch e:
        print(e.kind, e.message)
