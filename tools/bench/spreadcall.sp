func add3(a, b, c):
    return a + b + c
func run():
    let s = 0
    let v = [1, 2, 3]
    for i in range(1000000):
        v[0] = i % 10
        s += add3(...v)
    print(s)
run()
