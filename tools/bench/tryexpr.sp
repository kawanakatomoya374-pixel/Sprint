func half(i):
    if i % 100 == 0:
        throw error("E", "x")
    return i % 9
func run():
    let s = 0
    for i in range(500000):
        s += try half(i) else 100
    print(s)
run()
