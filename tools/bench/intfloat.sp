func run():
    let s = 0.0
    for i in range(10000000):
        s += i * 0.5 + i / 4
    print(to_int(s))
run()
