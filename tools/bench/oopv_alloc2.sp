class Vec:
    let x = 0
    let y = 0
    func init(self, x, y):
        self.x = x
        self.y = y
    func dot(self, o):
        return self.x * o.x + self.y * o.y
    func add(self, o):
        return Vec(self.x + o.x, self.y + o.y)
let w = Vec(3, 4)
let s = 0
for i in range(3000000):
    let v = Vec(i % 100, i % 7)
    let u = v.add(w)
    s = (s + u.dot(w)) % 1000003
print(s)
