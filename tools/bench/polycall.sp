# one call site, several classes
class Sq:
    let s = 0
    func init(self, s):
        self.s = s
    func area(self):
        return self.s * self.s
class Rc:
    let w = 0
    let h = 0
    func init(self, w, h):
        self.w = w
        self.h = h
    func area(self):
        return self.w * self.h
class Tr:
    let b = 0
    let h = 0
    func init(self, b, h):
        self.b = b
        self.h = h
    func area(self):
        return self.b * self.h // 2
func run():
    let shapes = []
    for i in range(300):
        match i % 3:
            case 0 => shapes.append(Sq(i % 10))
            case 1 => shapes.append(Rc(i % 7, i % 11))
            case _ => shapes.append(Tr(i % 13, i % 5))
    let s = 0
    for r in range(3000):
        for sh in shapes:
            s += sh.area()
    print(s)
run()
