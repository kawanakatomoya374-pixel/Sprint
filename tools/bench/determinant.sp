# Gaussian elimination with partial pivoting on nested arrays
import math
func run():
    let n = 120
    let seed = 37
    let acc = 0.0
    for rep in range(120):
        let a = []
        for i in range(n):
            let row = []
            for j in range(n):
                seed = (seed * 16807) % 2147483647
                row.append((seed % 2000 - 1000) / 1000.0)
            a.append(row)
        let logdet = 0.0
        for c in range(n):
            let p = c
            for r in range(c + 1, n):
                if math.abs(a[r][c]) > math.abs(a[p][c]):
                    p = r
            a[c], a[p] = a[p], a[c]
            let pivot = a[c][c]
            logdet += math.abs(pivot)
            for r in range(c + 1, n):
                let f = a[r][c] / pivot
                let rr = a[r]
                let rc = a[c]
                for j in range(c, n):
                    rr[j] -= f * rc[j]
        acc += logdet
    print(acc)
run()
