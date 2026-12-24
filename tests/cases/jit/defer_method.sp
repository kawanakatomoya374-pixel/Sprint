# defer of built-in methods is compiled; other receivers, function arguments and errors are left to the interpreter
class R:
    let n = 0
    func close(self):
        self.n += 1
let log = []
let r = R()
func a(i):
    defer log.append(i)
    return len(log)
func b(i):
    defer r.close()
    return i
func two(i):
    defer log.append(1)
    defer log.append(2)
    if i % 2 == 0:
        return log.pop()
    return i
func hof(i):
    let xs = [3, 1, 2]
    defer xs.map(x => -x)
    return xs[0] + i
func bad(v):
    defer log.append(v)
    defer v.append(1)
    return 1
func deep(i):
    let s = 0
    for k in range(3):
        defer log.append(k)
        s += k + i
    return s
func run():
    let s = 0
    for i in range(3000):
        s += a(i) + b(i) + two(i) + hof(i) + deep(i)
    print(s, len(log), r.n)
    let arr = []
    for i in range(2000):
        try:
            if i == 1500:
                s += bad("x")
            else:
                s += bad(arr)
        catch e:
            for ln in e.trace.split("\n"):
                if len(ln) > 0:
                    print(ln.split(".sp:")[1])
            print(e.message)
    print(s, len(log), len(arr))
run()
