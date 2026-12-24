# small vector objects allocated in arithmetic
import math
class Vec:
    let x = 0.0
    let y = 0.0
    func init(self, x, y):
        self.x = x
        self.y = y
    func add(self, o):
        return Vec(self.x + o.x, self.y + o.y)
    func len(self):
        return math.sqrt(self.x * self.x + self.y * self.y)
func run():
    let s = 0.0
    for i in range(600000):
        let v = Vec(i % 10 * 1.0, 1.0).add(Vec(2.0, i % 7 * 1.0))
        s += v.len()
    print(s)
run()
