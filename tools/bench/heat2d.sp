# 2-D heat equation on nested float arrays
func run():
    let n = 100
    let a = [[0.0 for j in range(n)] for i in range(n)]
    let b = [[0.0 for j in range(n)] for i in range(n)]
    for i in range(n):
        a[0][i] = 100.0
        b[0][i] = 100.0
    for t in range(2500):
        for i in range(1, n - 1):
            let up = a[i - 1]
            let mid = a[i]
            let dn = a[i + 1]
            let out = b[i]
            for j in range(1, n - 1):
                out[j] = mid[j] + 0.2 * (up[j] + dn[j] + mid[j - 1] + mid[j + 1] - 4.0 * mid[j])
        let c = a
        a = b
        b = c
    let s = 0.0
    for row in a:
        for v in row:
            s += v
    print(s)
run()
