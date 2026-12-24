# tables used as sets: union and intersection
func run():
    let s = 0
    for r in range(1500):
        let a = {}
        let b = {}
        for i in range(400):
            a[(i * 3 + r) % 1000] = true
            b[(i * 5 + r) % 1000] = true
        let inter = 0
        let uni = len(b)
        for k, v in a:
            if k in b:
                inter += 1
            else:
                uni += 1
        s += inter * 1000 + uni
    print(s)
run()
