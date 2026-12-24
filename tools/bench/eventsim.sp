# discrete event simulation: a queue of events with handlers
class Sim:
    let now = 0
    let q = []
    let served = 0
    let waiting = 0
    func init(self):
        self.q = []
    func at(self, t, kind, id):
        let e = {t: t, kind: kind, id: id}
        let i = len(self.q)
        self.q.append(e)
        while i > 0 and self.q[i - 1].t < t:
            self.q[i] = self.q[i - 1]
            i -= 1
        self.q[i] = e
    func step(self):
        let e = self.q.pop()
        self.now = e.t
        if e.kind == "arrive":
            self.waiting += 1
            self.at(e.t + 3 + e.id % 4, "leave", e.id)
            self.at(e.t + 5, "arrive", e.id + 1)
        else:
            self.waiting -= 1
            self.served += 1
func run():
    let s = Sim()
    for i in range(8):
        s.at(i, "arrive", i * 1000)
    for i in range(600000):
        s.step()
    print(s.now, s.served, s.waiting)
run()
