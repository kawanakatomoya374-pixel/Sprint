# digits of pi with a spigot
func run():
    let out = 0
    for r in range(4):
        let n = 600
        let size = n * 10 // 3 + 1
        let a = [2 for i in range(size)]
        let nines = 0
        let pre = 0
        for j in range(n):
            let q = 0
            for i in range(size - 1, 0, -1):
                let x = 10 * a[i] + q * (i + 1)
                a[i] = x % (2 * i + 1)
                q = x // (2 * i + 1)
            let x = 10 * a[0] + q
            a[0] = x % 10
            q = x // 10
            if q == 9:
                nines += 1
            elif q == 10:
                out = (out * 10 + pre + 1) % 1000003
                nines = 0
                pre = 0
            else:
                out = (out * 10 + pre) % 1000003
                while nines > 0:
                    out = (out * 10 + 9) % 1000003
                    nines -= 1
                pre = q
    print(out)
run()
