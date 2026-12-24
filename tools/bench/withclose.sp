# with blocks: scoped resources
class Lock:
    let depth = 0
    let total = 0
    func open(self):
        self.depth += 1
        return self
    func close(self):
        self.depth -= 1
        self.total += 1
func run():
    let l = Lock()
    let s = 0
    for i in range(3000000):
        with h = l.open():
            s += h.depth
    print(s, l.depth, l.total)
run()
