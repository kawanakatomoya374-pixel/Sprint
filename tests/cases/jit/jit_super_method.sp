# super.method() chains inside hot loops, with the receiver switching class (and a method with an error path) mid-loop
class Base:
    let v = 0
    func init(self, v):
        self.v = v
    func val(self):
        return self.v
    func boom(self):
        return 10 // self.v
class Mid extends Base:
    override func val(self):
        return super.val() + 1
    override func boom(self):
        return super.boom() + 1
class Leaf extends Mid:
    override func val(self):
        return super.val() * 2 % 1000003
class Leaf2 extends Mid:
    override func val(self):
        return super.val() * 5 % 1000003
let objs = [Leaf(5), Leaf2(7), Mid(3)]
let s = 0
for i in range(9000):
    let o = objs[(i // 1500) % 3]
    o.v = i % 100
    s = (s + o.val()) % 1000003
print(s)
let caught = 0
let o = Leaf(0)
for i in range(400):
    o.v = 5 if i < 300 else 0
    try:
        s += o.boom()
    catch e:
        caught += 1
print(s, caught)
