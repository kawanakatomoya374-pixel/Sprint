# convex hull (monotone chain) over records
func cross(o, a, b):
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x)
func run():
    let s = 0
    for r in range(100):
        let ps = [{x: (i * 7919 + r) % 1009, y: (i * 104729 + r * 7) % 997} for i in range(1000)]
        ps.sort((a, b) => a.x < b.x if a.x != b.x else a.y < b.y)
        let h = []
        for p in ps:
            while len(h) >= 2 and cross(h[len(h) - 2], h[len(h) - 1], p) <= 0:
                h.pop()
            h.append(p)
        s += len(h)
        for p in h:
            s += p.x
    print(s)
run()
