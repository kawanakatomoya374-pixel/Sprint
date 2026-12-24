# iterative segment tree: point update, range sum
class Seg:
    let n = 0
    let t = []
    func init(self, n):
        self.n = n
        self.t = [0 for i in range(2 * n)]
    func update(self, i, v):
        i += self.n
        self.t[i] = v
        while i > 1:
            i = i // 2
            self.t[i] = self.t[2 * i] + self.t[2 * i + 1]
    func sum(self, l, r):
        let s = 0
        l += self.n
        r += self.n
        while l < r:
            if l % 2 == 1:
                s += self.t[l]
                l += 1
            if r % 2 == 1:
                r -= 1
                s += self.t[r]
            l = l // 2
            r = r // 2
        return s
func run():
    let st = Seg(4096)
    let s = 0
    for i in range(400000):
        st.update((i * 7919) % 4096, i % 1000)
        let a = (i * 31) % 4096
        let b = (i * 17) % 4096
        s += st.sum(a, b) if a < b else st.sum(b, a)
    print(s)
run()
