class C0:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 2 + x) % 1009
class C1:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 3 + x) % 1009
class C2:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 4 + x) % 1009
class C3:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 5 + x) % 1009
class C4:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 6 + x) % 1009
class C5:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 7 + x) % 1009
class C6:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 8 + x) % 1009
class C7:
    let a = 0
    func init(self, a):
        self.a = a
    func step(self, x):
        return (self.a * 9 + x) % 1009
let objs = []
for i in range(4000):
    let k = i % 8
    if k == 0:
        objs.append(C0(i % 17))
    elif k == 1:
        objs.append(C1(i % 17))
    elif k == 2:
        objs.append(C2(i % 17))
    elif k == 3:
        objs.append(C3(i % 17))
    elif k == 4:
        objs.append(C4(i % 17))
    elif k == 5:
        objs.append(C5(i % 17))
    elif k == 6:
        objs.append(C6(i % 17))
    elif k == 7:
        objs.append(C7(i % 17))
let s = 0
for r in range(800):
    for o in objs:
        s = (s + o.step(r)) % 1000003
print(s)
