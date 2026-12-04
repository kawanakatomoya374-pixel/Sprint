class Sq:
    let s = 0
    func init(self, s):
        self.s = s
    func area(self):
        return self.s * self.s
class Rect:
    let w = 0
    let h = 0
    func init(self, w, h):
        self.w = w
        self.h = h
    func area(self):
        return self.w * self.h
let xs = []
for i in range(1000):
    if i % 2 == 0:
        xs.append(Sq(i % 17 + 1))
    else:
        xs.append(Rect(i % 13 + 1, i % 7 + 1))
let s = 0
for r in range(3000):
    for x in xs:
        s += x.area()
print(s)
