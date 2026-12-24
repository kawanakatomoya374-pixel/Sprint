# table with float keys
func run():
    let t = {}
    for i in range(1000):
        t[i * 0.5 + 0.25] = i
    let s = 0
    for r in range(5000):
        for i in range(1000):
            s += t[i * 0.5 + 0.25]
    print(s)
run()
