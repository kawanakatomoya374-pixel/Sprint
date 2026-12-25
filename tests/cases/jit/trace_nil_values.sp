class P:
    let x
    let y = 1
    func init(self, x, y = nil):
        self.x = x
        self.y = y
    func set(self, v = nil):
        self.x = v
func none(i):
    if i >= 0:
        return
    return i
func opt(a, b = nil):
    return b
func cell():
    let c = 1
    func s(v = nil):
        c = v
    func g():
        return c
    return [s, g]
func lst(...xs):
    return xs[1]
func run(n):
    let p = P(1)
    let q = nil
    let t = {}
    let arr = []
    let fixed = [1, 2, 3]
    let last = 5
    let cs = cell()
    let st = ""
    for i in range(n):
        p.set()
        last = none(i)
        q = P(i, opt(i))
        t[i % 7] = none(i)
        cs[0]()
    print(p.x, last, q.y, len(t), cs[1]())
    for i in range(n):
        arr.append(none(i))
    print(arr[n - 1], len(arr))
    for i in range(n):
        fixed[i % 3] = opt(i)
    print(fixed)
    for i in range(n):
        st = f"{opt(i)}{none(i)}{lst(1, nil)}"
    print(st)
    for i in range(n):
        p.y = none(i)
        last = [none(i), i]
    print(p.y, last)
    let k = 0
    for i in range(n):
        let z = none(i)
        if z == nil and opt(i, i) == i and not none(i) and lst(i, nil) == nil and none(i) == opt(i) and none(i) != 0:
            k += (none(i) ?? 2)
    print(k)
    for i in range(n):
        let z = opt(i)
        last = z if i % 2 == 0 else i
        q = (none(i) or opt(i))
    print(last, q)
run(5000)
