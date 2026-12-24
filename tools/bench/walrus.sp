# assignment expressions and chained comparisons in loop conditions
func run():
    let a = [(i * 37) % 101 for i in range(1000)]
    let s = 0
    for r in range(15000):
        let i = 0
        while (v := a[i]) >= 0 and i < 998:
            if 20 <= v < 80:
                s += v
            i += 1
    print(s)
run()
