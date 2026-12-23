class Vec:
    let x = 0
    let y = 0
    func init(self, x, y):
        self.x = x
        self.y = y
    func __add(self, o):
        return Vec(self.x + o.x, self.y + o.y)
func run():
    let acc = Vec(0, 0)
    let d = Vec(1, 2)
    for i in range(1000000):
        acc = acc + d
    print(acc.x, acc.y)
run()
