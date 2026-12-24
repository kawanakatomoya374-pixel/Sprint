# __index / __setindex / __len hooks: a matrix class
class Vec:
    let d = []
    func init(self, n):
        self.d = [0 for i in range(n)]
    func __index(self, i):
        return self.d[i]
    func __setindex(self, i, v):
        self.d[i] = v
    func __len(self):
        return len(self.d)
func run():
    let v = Vec(100)
    for r in range(16000):
        for i in range(1, len(v)):
            v[i] = (v[i] + v[i - 1] + i) % 1009
    print(v[99], v[50])
run()
