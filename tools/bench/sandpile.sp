# abelian sandpile, repeated toppling
func run():
    let n = 41
    let g = [0 for i in range(n * n)]
    g[20 * n + 20] = 24000
    let steps = 0
    let active = true
    while active:
        active = false
        for y in range(1, n - 1):
            for x in range(1, n - 1):
                let i = y * n + x
                let v = g[i]
                if v >= 4:
                    let k = v // 4
                    g[i] = v % 4
                    g[i - 1] += k
                    g[i + 1] += k
                    g[i - n] += k
                    g[i + n] += k
                    active = true
                    steps += 1
    print(steps, g[20 * n + 20], g[10 * n + 12])
run()
