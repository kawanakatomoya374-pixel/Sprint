class Box:
    let t = 0
    func put(self, a, b = 2, c = 3):
        self.t += a + b + c
func run():
    let x = Box()
    for i in range(2000000):
        x.put(i % 4)
        x.put(1, c = 5)
    print(x.t)
run()
