# lexical state machine driven by method calls on objects
class Machine:
    let state = 0
    let words = 0
    let numbers = 0
    func feed(self, c):
        if c < 10:
            if self.state != 1:
                self.numbers += 1
                self.state = 1
        elif c < 36:
            if self.state != 2:
                self.words += 1
                self.state = 2
        else:
            self.state = 0
func run():
    let m = Machine()
    let seed = 31
    for i in range(15000000):
        seed = (seed * 16807) % 2147483647
        m.feed(seed % 40)
    print(m.words, m.numbers)
run()
