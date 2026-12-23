# enumerate and indexed pairs
func run():
    let a = [i % 17 for i in range(1000)]
    let b = [i % 23 for i in range(1000)]
    let s = 0
    for r in range(300):
        for i, v in enumerate(a):
            s += i % 3 * v
        for j in range(len(a)):
            s += a[j] * b[j]
    print(s)
run()
