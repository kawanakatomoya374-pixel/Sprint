func run():
    let n = 30
    let g = [[[i + j + k for k in range(n)] for j in range(n)] for i in range(n)]
    let s = 0
    for r in range(20):
        for i in range(n):
            for j in range(n):
                for k in range(n):
                    s += g[i][j][k]
    print(s)
run()
