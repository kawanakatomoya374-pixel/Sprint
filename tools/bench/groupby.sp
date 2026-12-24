# group records by a string key, then aggregate
func run():
    let cities = ["oslo", "rome", "lima", "cairo", "delhi", "paris", "tokyo", "quito"]
    let total = 0
    for r in range(1000):
        let groups = {}
        for i in range(2000):
            let c = cities[(i * 7 + r) % 8]
            let g = groups[c]
            if g == nil:
                g = []
                groups[c] = g
            g.append(i)
        for k, g in groups:
            let m = 0
            for v in g:
                if v > m:
                    m = v
            total += m + len(g)
    print(total)
run()
