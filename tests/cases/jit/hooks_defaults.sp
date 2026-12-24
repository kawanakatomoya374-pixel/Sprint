class V:
    let x = 0
    func init(self, x):
        self.x = x
    func __add(self, o):
        return V((self.x + o.x) % 100003)
    func __sub(self, o):
        return V(self.x - o.x)
    func __mul(self, o):
        return self.x * o.x % 1009
    func __mod(self, o):
        return self.x % o
    func put(self, a, b = 2, c = "c"):
        self.x = (self.x + a + b + len(c)) % 100003
        return b
func run():
    let a = V(0)
    let d = V(3)
    let s = 0
    for i in range(200000):
        a = a + d
        a = a + V(i)
        s += (a - d).x % 7 + a * d + a % 5
        s += a.put(i % 3) + a.put(1, 7) + a.put(1, 7, "xyz")
    print(a.x, s)
    let t = V(1)
    try:
        for i in range(100000):
            let o = d
            if i == 60000:
                o = "s"
            t = t + o
    catch e:
        print(e.kind, e.message)
        for ln in e.trace.split("\n"):
            if len(ln) > 0:
                print(ln.split(".sp:")[1])
    print(t.x)
    try:
        for i in range(100000):
            let o = d
            if i == 60000:
                o = nil
            t = t - o
    catch e:
        print(e.kind, e.message)
        for ln in e.trace.split("\n"):
            if len(ln) > 0:
                print(ln.split(".sp:")[1])
    print(t.x)
run()
