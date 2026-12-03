class Acc:
    let x = 0
    let y = 0
    func init(self, x, y):
        self.x = x
        self.y = y
    func get_x(self):
        return self.x
    func set_x(self, v):
        self.x = v
    func get_y(self):
        return self.y
    func add_y(self, d):
        self.y += d
let a = Acc(1, 2)
let s = 0
for i in range(4000000):
    a.set_x(a.get_x() + 1)
    a.add_y(a.get_x() % 3)
    s = (s + a.get_y()) % 1000003
print(s)
