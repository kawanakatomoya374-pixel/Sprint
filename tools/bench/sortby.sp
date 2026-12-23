# sort records with a comparison key
func run():
    let s = 0
    for r in range(20):
        let a = [{id: i, score: (i * 7919 + r) % 1009} for i in range(2000)]
        a.sort(func(x, y): x.score * 10000 + x.id < y.score * 10000 + y.id)
        s += a[0].id + a[len(a) - 1].id
    print(s)
run()
