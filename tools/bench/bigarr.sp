# large array fill and sum
func run():
    let s = 0
    for r in range(5):
        let a = []
        for i in range(1000000):
            a.append(i * 2)
        for v in a:
            s += v
    print(s)
run()
