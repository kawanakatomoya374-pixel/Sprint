func make(a):
    func mid(b):
        func inner(c):
            return a + b + c
        return inner
    return mid
func run():
    let s = 0
    for i in range(500000):
        s += make(i % 5)(2)(3)
    print(s)
run()
