# Class template: fields, init, methods, inheritance.
class Shape:
    let name = "shape"
    func init(self, name):
        self.name = name
    func area(self):
        return 0
    func describe(self):
        return self.name .. " area " .. to_string(self.area())

class Rect extends Shape:
    let w = 0
    let h = 0
    override func init(self, w, h):
        self.name = "rect"
        self.w = w
        self.h = h
    override func area(self):
        return self.w * self.h

class Square extends Rect:
    override func init(self, s):
        self.name = "square"
        self.w = s
        self.h = s

for s in [Shape("blob"), Rect(2, 3), Square(4)]:
    print(s.describe())
print(is_instance(Square(1), Rect), is_instance(Rect(1, 1), Square))
