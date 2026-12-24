# insert and delete keys all the time
func run():
    let t = {}
    let s = 0
    for i in range(1500000):
        t[i] = i * 2
        if i >= 100:
            s += t[i - 100]
            delete(t, i - 100)
    print(s, len(t))
run()
