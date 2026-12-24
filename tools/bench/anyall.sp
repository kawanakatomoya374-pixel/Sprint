func run():
    let a = [i for i in range(200)]
    let n = 0
    for r in range(3000):
        if a.any(x => x > 150 + r % 10):
            n += 1
        if a.all(x => x >= 0):
            n += 1
        n += a.reduce((p, x) => p + x, 0) % 7
    print(n)
run()
