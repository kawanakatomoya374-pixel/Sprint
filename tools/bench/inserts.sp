# insert and remove in the middle of small arrays
func run():
    let s = 0
    for r in range(3000):
        let a = []
        for i in range(60):
            a.insert((i * 7) % (len(a) + 1), i)
        while len(a) > 10:
            s += a.remove_at((r + len(a)) % len(a))
    print(s)
run()
