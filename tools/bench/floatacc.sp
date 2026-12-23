# float accumulation through function calls: numeric integration
func f(x):
    return 4.0 / (1.0 + x * x)
func integrate(a, b, n):
    let h = (b - a) / n
    let s = (f(a) + f(b)) / 2.0
    for i in range(1, n):
        s += f(a + i * h)
    return s * h
func run():
    let t = 0.0
    for r in range(150):
        t += integrate(0.0, 1.0, 300000)
    print(t)
run()
