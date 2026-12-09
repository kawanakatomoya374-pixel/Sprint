# a hot loop calling functions with default parameters: all arguments given, then some omitted
class Acc:
    let v = 0
    func add(self, x, k = 2):
        return x * k + self.v
func f(a, b = 10):
    return a + b
let acc = Acc()
let s = 0
for i in range(3000):
    s += f(i, 3)
    s += acc.add(i, 4)
print(s)
let t = 0
for i in range(3000):
    t += f(i)
    t += acc.add(i)
print(t)
let u = 0
for i in range(3000):
    u += f(i, i) + acc.add(i, 1)
    if i == 2500:
        u += f(1)
print(u)
