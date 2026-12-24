# a guard that fails after super.method was looked up: the interpreter goes on from the load of the class
class A:
    let v = 1
    func init(self, v):
        self.v = v
    func m(self, x, y = 2):
        return x * y + self.v
class B extends A:
    override func m(self, x, y = 3):
        return super.m(x + 1, y - 1) + 1
func id(x):
    return x
func add(x, y):
    return x + y
func work(a, b, n, xs, t, o, p):
    let c = 0
    let d = {"k": 1}
    let u = {}
    let ys = [0, 0, 0, 0, 0, 0, 0, 0]
    let i = n
    t[i % 8] = (o.m(t[i % 8]) + 7) != 1
func main():
    for k in range(300):
        let xs = [1 for z in range(8)]
        let t = {}
        for j in range(8):
            t[j] = 3
        let o = B(k % 4)
        try:
            let q = work(2, 2, k % 9, xs, t, o, B(2))
            if k > 294:
                print(q, xs, t, o.v)
        catch e:
            if k > 294:
                print(e)
    for k in range(90):
        let xs = [1 for z in range(8)]
        let t = {}
        for j in range(8):
            t[j] = j * 0.5
        let o = B(k % 4)
        try:
            let q = work(2, 2, k % 9, xs, t, o, B(2))
            if k > 84:
                print(q, xs, t, o.v)
        catch e:
            if k > 84:
                print(e)
    for k in range(300):
        let xs = [1 for z in range(8)]
        let t = {}
        for j in range(8):
            t[j] = 3
        let o = A(k % 4)
        try:
            let q = work(-3, 1, k % 9, xs, t, o, B(2))
            if k > 294:
                print(q, xs, t, o.v)
        catch e:
            if k > 294:
                print(e)
    for k in range(90):
        let xs = [0.5 for z in range(8)]
        let t = {}
        for j in range(8):
            t[j] = j
        let o = B(k % 4)
        try:
            let q = work(0.0, 4611686018427387904, k % 9, xs, t, o, B(2))
            if k > 84:
                print(q, xs, t, o.v)
        catch e:
            if k > 84:
                print(e)
main()
