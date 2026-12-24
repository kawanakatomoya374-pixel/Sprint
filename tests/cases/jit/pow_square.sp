# x ** 2 is compiled as a multiplication: int and float values, and an int overflow raised from a hot loop
func run():
    let s = 0
    let f = 0.0
    for i in range(100000):
        let x = i % 1000 - 500
        s += x ** 2
        f += (x + 0.1) ** 2
    print(s)
    print(f)
    let big = 3037000000
    try:
        for i in range(100000):
            let y = big + i
            s = y ** 2
    catch e:
        print(e.message)
    print(s)
run()
