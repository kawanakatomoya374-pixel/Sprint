class B:
    let v = 0
    func init(self):
        self.v = 1
    func add(self, k):
        self.v += k
        return self
    func mul(self, k):
        self.v = self.v * k % 1000003
        return self
    func get(self):
        return self.v
let s = 0
for i in range(1500000):
    let b = B()
    s = (s + b.add(i).mul(3).add(7).mul(5).get()) % 1000003
print(s)
