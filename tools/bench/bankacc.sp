# getters, setters and validation through methods
class Account:
    let bal = 0
    let log = 0
    func init(self, b):
        self.bal = b
    func balance(self):
        return self.bal
    func deposit(self, n):
        if n <= 0:
            return false
        self.bal += n
        self.log += 1
        return true
    func withdraw(self, n):
        if n > self.balance():
            return false
        self.bal -= n
        self.log += 1
        return true
func transfer(a, b, n):
    if a.withdraw(n):
        b.deposit(n)
        return true
    return false
func run():
    let accs = [Account(1000 * (i + 1)) for i in range(10)]
    let ok = 0
    for i in range(2000000):
        if transfer(accs[i % 10], accs[(i * 7 + 3) % 10], (i * 31) % 500):
            ok += 1
    let s = 0
    for a in accs:
        s += a.balance() * 3 + a.log
    print(ok, s)
run()
