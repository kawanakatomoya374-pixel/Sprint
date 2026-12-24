# table comprehension and lookup
func run():
    let s = 0
    for r in range(1500):
        let t = {(i * 7 + r): i for i in range(500)}
        for i in range(0, 3500, 7):
            if (i + r) in t:
                s += t[i + r]
    print(s)
run()
