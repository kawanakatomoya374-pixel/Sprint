# an object held in a field: read in a hot loop, then the field is re-pointed to another class, to a same-class object, and to nil
class P:
    let n = 0
    func tick(self, d):
        self.n = (self.n + d) % 1009
        return self.n
class Q:
    let n = 0
    func tick(self, d):
        self.n = (self.n * 3 + d) % 1009
        return self.n
class Holder:
    let p = nil
    func init(self, p):
        self.p = p
    func go(self, d):
        return self.p.tick(d)
let h = Holder(P())
let s = 0
for i in range(6000):
    if i == 2000:
        h.p = Q()
    if i == 4000:
        h.p = P()
    s = (s + h.go(i % 11)) % 1000003
print(s)
let caught = 0
for i in range(600):
    if i == 400:
        h.p = nil
    try:
        s = (s + h.go(i % 5)) % 1000003
    catch e:
        caught += 1
print(s, caught)
