# curried functions: a closure created per call
func run():
    let add = a => b => a + b
    let s = 0
    for i in range(5000000):
        s += add(i)(3) % 7
    print(s)
run()
