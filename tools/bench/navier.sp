import math
let N = 96
let SZ = (N + 2) * (N + 2)
func lin_solve(x, x0, a, c):
    let inv = 1.0 / c
    for k in range(20):
        for j in range(1, N + 1):
            let row = j * (N + 2)
            for i in range(1, N + 1):
                let p = row + i
                x[p] = (x0[p] + a * (x[p - 1] + x[p + 1] + x[p - N - 2] + x[p + N + 2])) * inv
let x = []
let x0 = []
for i in range(SZ):
    x.append(0.0)
    x0.append(((i * 7) % 13) * 0.1)
for step in range(12):
    lin_solve(x, x0, 0.2, 1.8)
let t = 0.0
for i in range(SZ):
    t += x[i]
print(math.floor(t * 1000))
