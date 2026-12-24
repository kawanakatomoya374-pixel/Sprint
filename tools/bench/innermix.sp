func run():
    let dx = [1, 0, -1, 0]
    let s = 0
    for i in range(3000000):
        for d in dx:
            s += d * i
        for k in range(3):
            s += k
        for k in range(i & 3, 4):
            s ^= k
    print(s)
run()
