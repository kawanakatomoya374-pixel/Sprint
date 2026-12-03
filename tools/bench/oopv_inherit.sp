class Base:
    let v = 0
    func init(self, v):
        self.v = v
    func val(self):
        return self.v
class Mid extends Base:
    override func val(self):
        return super.val() + 1
class Leaf extends Mid:
    override func val(self):
        return super.val() * 2 % 1000003
let o = Leaf(5)
let s = 0
for i in range(3000000):
    o.v = i % 100
    s = (s + o.val()) % 1000003
print(s)
