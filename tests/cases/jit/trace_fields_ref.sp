# arrays, strings and tables held in instance fields and in captured variables, and loops whose body does not start with a comparison
class Bag:
    let d = nil
    let s = ""
    let t = nil
    let n = 0
    func init(self, s):
        self.d = []
        self.s = s
        self.t = {}
    func push(self, v):
        self.d.append(v)
    func pop(self):
        return self.d.pop()
    func get(self, i):
        return self.d[i]
    func put(self, i, v):
        self.d[i] = v
    func size(self):
        return len(self.d)
    func empty(self):
        return len(self.d) == 0
    func byte(self, i):
        return self.s[i % len(self.s)]
    func look(self, k):
        let v = self.t[k]
        if v == nil:
            v = k * k
            self.t[k] = v
        else:
            self.n += 1
        return v
func fields():
    let b = Bag("hello, 世界")
    let x = 0
    for r in range(40):
        for i in range(60):
            b.push(i + r)
        for i in range(b.size()):
            b.put(i, b.get(i) + 1)
            x += b.get(i) ^ b.byte(i)
        while not b.empty():
            x += b.pop()
        for i in range(100):
            x += b.look(i * 7 % 50)
    print(x, b.n, len(b.t), b.size())
func swapped():
    # the field's array is replaced, and changes its element type, while the loop is compiled
    let b = Bag("ab")
    for i in range(100):
        b.push(i)
    let x = 0.0
    for r in range(3000):
        x += b.get(r % 100)
        if r == 1500:
            let c = []
            for i in range(100):
                c.append(i + 0.5)
            b.d = c
        if r == 2500:
            let c = []
            for i in range(100):
                c.append(1)
            b.d = c
            b.s = "xyz"
        x += b.byte(r)
    print(x)
func closure(n):
    let buf = []
    for i in range(n):
        buf.append(i * 3)
    let pos = 0
    let text = "sprint"
    func next():
        let v = buf[pos % n] + text[pos % len(text)]
        pos += 1
        return v
    return next
func sentinel():
    let a = []
    for i in range(500):
        a.append(i * 7 % 91)
    a.append(-1)
    let t = 0
    for r in range(50):
        let i = 0
        while true:
            let v = a[i]
            if v < 0:
                break
            t += v
            i += 1
        i = 0
        while true:
            i += 3
            t ^= i
            if i * i > 90000:
                break
    print(t)
func ints(n):
    let r = []
    for i in range(n):
        r.append(i)
    return r
func past_end(a):
    let i = 0
    let t = 0
    while true:
        let v = a[i]
        t += v
        i += 1
        if t < 0:
            break
    return t
fields()
swapped()
let f = closure(50)
let s = 0
for i in range(5000):
    s += f()
print(s)
sentinel()
try:
    print(past_end(ints(1000)))
catch e:
    print("error:", e)
