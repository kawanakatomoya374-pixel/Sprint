# reverse, copy, index_of, contains, extend
func run():
    let base = [(i * 31) % 97 for i in range(64)]
    let s = 0
    for r in range(60000):
        let a = base.copy()
        a.reverse()
        a.append(r)
        s += a.index_of(r % 97) + a[0]
        if a.contains(200):
            s += 1
    print(s)
run()
