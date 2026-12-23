# binary heap priority queue as a class
class Heap:
    let a = nil
    func init(self):
        self.a = []
    func push(self, v):
        let a = self.a
        a.append(v)
        let i = len(a) - 1
        while i > 0:
            let p = (i - 1) // 2
            if a[p] <= a[i]:
                break
            a[p], a[i] = a[i], a[p]
            i = p
    func pop(self):
        let a = self.a
        let top = a[0]
        let last = a.pop()
        if len(a) > 0:
            a[0] = last
            let i = 0
            let n = len(a)
            while true:
                let c = 2 * i + 1
                if c >= n:
                    break
                if c + 1 < n and a[c + 1] < a[c]:
                    c += 1
                if a[i] <= a[c]:
                    break
                a[c], a[i] = a[i], a[c]
                i = c
        return top
func run():
    let h = Heap()
    let seed = 1
    let s = 0
    for i in range(200000):
        seed = (seed * 16807) % 2147483647
        h.push(seed % 100000)
        if i % 3 == 0:
            s += h.pop()
    while len(h.a) > 0:
        s = (s + h.pop()) % 1000000007
    print(s)
run()
