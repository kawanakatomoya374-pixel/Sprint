# binary indexed tree: inversion counting
func run():
    let n = 4096
    let total = 0
    for r in range(200):
        let t = [0 for i in range(n + 1)]
        for i in range(n):
            let v = (i * 2654435 + r * 7) % n
            let k = v + 1
            let c = 0
            while k > 0:
                c += t[k]
                k -= k & -k
            total += i - c
            k = v + 1
            while k <= n:
                t[k] += 1
                k += k & -k
    print(total)
run()
