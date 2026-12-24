class P:
    let x = 0
    let v = 0
    func init(self, x, v):
        self.x = x
        self.v = v
    func step(self):
        self.x += self.v
        if self.x > 1000 or self.x < 0:
            self.v = -self.v
func run():
    let ps = [P(i % 1000, i % 7 + 1) for i in range(1000)]
    for r in range(1000):
        for p in ps:
            p.step()
    let s = 0
    for p in ps:
        s += p.x
    print(s)
run()
