class Engine:
    let rpm = 0
    func init(self):
        self.rpm = 1
    func tick(self, d):
        self.rpm = (self.rpm + d) % 7919
        return self.rpm
class Wheel:
    let turns = 0
    func spin(self, r):
        self.turns = (self.turns + r) % 104729
        return self.turns
class Car:
    let eng = nil
    let w = nil
    func init(self):
        self.eng = Engine()
        self.w = Wheel()
    func update(self, d):
        return self.w.spin(self.eng.tick(d))
let c = Car()
let s = 0
for i in range(3000000):
    s = (s + c.update(i % 13)) % 1000003
print(s)
