# array slicing: sliding windows
func run():
    let a = [(i * 37) % 101 for i in range(2000)]
    let best = 0
    for r in range(200):
        for i in range(len(a) - 16):
            let w = a[i:i + 16]
            let s = w[0] + w[15] + len(w) + r
            if s > best:
                best = s
    print(best)
run()
