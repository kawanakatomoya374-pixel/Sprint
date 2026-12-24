# a hash map written in the language: open addressing in arrays
class Map:
    let keys = []
    let vals = []
    let mask = 0
    let n = 0
    func init(self, cap):
        self.keys = [-1 for i in range(cap)]
        self.vals = [0 for i in range(cap)]
        self.mask = cap - 1
    func slot(self, k):
        let i = (k * 2654435761) & self.mask
        while self.keys[i] != -1 and self.keys[i] != k:
            i = (i + 1) & self.mask
        return i
    func put(self, k, v):
        let i = self.slot(k)
        if self.keys[i] == -1:
            self.keys[i] = k
            self.n += 1
        self.vals[i] = v
    func get(self, k):
        return self.vals[self.slot(k)]
func run():
    let m = Map(65536)
    let s = 0
    for r in range(80):
        for i in range(30000):
            m.put(i * 3, i + r)
        for i in range(30000):
            s += m.get(i * 3)
    print(s, m.n)
run()
