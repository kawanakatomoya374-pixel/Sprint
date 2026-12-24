# small inner loops inside a traced outer loop: fixed and changing numbers of turns, break, continue, nested, in a method, with calls
class V:
    let d = []
    func init(self, a, b, c):
        self.d = [a, b, c]
    func dot(self, o):
        let s = 0
        for i in range(3):
            s += self.d[i] * o.d[i]
        return s
func fixed(n):
    let m = [[1, 2, 3], [4, 5, 6], [7, 8, 9]]
    let v = [1, 0, 2]
    let s = 0
    for r in range(n):
        let o = [0, 0, 0]
        for i in range(3):
            let t = 0
            for j in range(3):
                t += m[i][j] * v[j]
            o[i] = t % 10
        v = o
        s += v[0] + 10 * v[1] + 100 * v[2]
    return s
func vary(n):
    let s = 0
    for i in range(n):
        for j in range(i % 5):
            s += j * i
        let k = i % 7
        while k > 0:
            if k == 3:
                k -= 1
                continue
            if s % 11 == 0:
                break
            s += k
            k -= 1
    return s
func each(n):
    let ls = [[1, 2], [3], [], [4, 5, 6]]
    let s = 0
    for i in range(n):
        for x in ls[i % 4]:
            s += x
        for q, x in [i, 2 * i]:
            s += q * x
    return s
func step(n):
    let s = 0
    for i in range(n):
        for j in range(9, 0, -4):
            s += j
        for j in range(i, i + 3):
            s += j
        for j in range(2, 2):
            s += 1000000
    return s
func stop(n):
    let s = 0
    for i in range(n):
        for j in range(4):
            if i == n - 10 and j == 2:
                return [s, i, j]
            s += i ^ j
    return s
func shrink(n):
    let a = [1, 2, 3, 4]
    let s = 0
    for i in range(n):
        for j in range(4):
            s += a[j]
        if i == n - 5:
            a.pop()
    return s
let a = V(1, 2, 3)
let b = V(4, 5, 6)
let t = 0
for i in range(3000):
    t += a.dot(b)
    a.d[i % 3] = i % 4
print(t, fixed(3000), vary(3000))
print(each(3000), step(3000), stop(3000))
try:
    print(shrink(3000))
catch e:
    print(e.kind, e.message)
