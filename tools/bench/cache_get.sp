func run():
    let cache = {}
    let s = 0
    for i in range(3000000):
        let k = i % 100
        let v = cache[k] ?? -1
        if v < 0:
            v = k * k
            cache[k] = v
        s += v
    print(s)
run()
