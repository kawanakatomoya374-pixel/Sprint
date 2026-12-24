# strongly connected components, recursive with shared state in a class
class Scc:
    let g = []
    let index = 0
    let idx = []
    let low = []
    let onst = []
    let st = []
    let count = 0
    func init(self, g):
        self.g = g
        self.idx = [-1 for i in range(len(g))]
        self.low = [0 for i in range(len(g))]
        self.onst = [false for i in range(len(g))]
        self.st = []
    func visit(self, v):
        self.idx[v] = self.index
        self.low[v] = self.index
        self.index += 1
        self.st.append(v)
        self.onst[v] = true
        for w in self.g[v]:
            if self.idx[w] < 0:
                self.visit(w)
                self.low[v] = self.low[v] if self.low[v] < self.low[w] else self.low[w]
            elif self.onst[w]:
                self.low[v] = self.low[v] if self.low[v] < self.idx[w] else self.idx[w]
        if self.low[v] == self.idx[v]:
            self.count += 1
            while true:
                let w = self.st.pop()
                self.onst[w] = false
                if w == v:
                    break
func run():
    let n = 100
    let g = [[] for i in range(n)]
    for i in range(n):
        g[i].append((i * 7 + 3) % n)
        g[i].append((i * i + 1) % n)
        if i % 3 == 0:
            g[i].append((i + 1) % n)
    let s = 0
    for r in range(6000):
        let t = Scc(g)
        for v in range(n):
            if t.idx[v] < 0:
                t.visit(v)
        s += t.count
    print(s)
run()
