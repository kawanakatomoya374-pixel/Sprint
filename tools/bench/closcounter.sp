# closures with private state, called through a table
func make(step):
    let n = 0
    return {inc: func(): n := n + step, get: func(): n}
func run():
    let cs = [make(i + 1) for i in range(8)]
    for i in range(3000000):
        cs[i % 8].inc()
    let s = 0
    for c in cs:
        s += c.get()
    print(s)
run()
