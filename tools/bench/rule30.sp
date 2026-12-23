# elementary cellular automaton
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let n = 2001
    let a = fill(n, 0)
    a[n // 2] = 1
    let count = 0
    for gen in range(8000):
        let b = fill(n, 0)
        for i in range(1, n - 1):
            let l = a[i - 1]
            let c = a[i]
            let r = a[i + 1]
            if l == 1:
                if c == 0 and r == 0:
                    b[i] = 1
            elif c == 1 or r == 1:
                b[i] = 1
        a = b
        count += a[n // 2]
    print(count)
run()
