# map / filter / reduce / any / find chains on arrays
func run():
    let a = [(i * 37) % 101 for i in range(200)]
    let s = 0
    for r in range(8000):
        s += a.map(x => x * 2 + r).filter(x => x % 3 == 0).reduce((p, x) => p + x, 0)
        if a.any(x => x == 100):
            s += a.find(x => x > 90)
    print(s)
run()
