# Gaussian elimination with partial pivoting
from math import abs
func run():
    let n = 40
    let s = 0.0
    for r in range(500):
        let a = [[((i * 17 + j * 31 + r) % 23) / 7.0 + (10.0 if i == j else 0.0) for j in range(n + 1)] for i in range(n)]
        for c in range(n):
            let p = c
            for i in range(c + 1, n):
                if abs(a[i][c]) > abs(a[p][c]):
                    p = i
            let t = a[c]
            a[c] = a[p]
            a[p] = t
            for i in range(c + 1, n):
                let f = a[i][c] / a[c][c]
                for j in range(c, n + 1):
                    a[i][j] -= f * a[c][j]
        let x = [0.0 for i in range(n)]
        for i in range(n - 1, -1, -1):
            let v = a[i][n]
            for j in range(i + 1, n):
                v -= a[i][j] * x[j]
            x[i] = v / a[i][i]
            s += x[i]
    print(s)
run()
