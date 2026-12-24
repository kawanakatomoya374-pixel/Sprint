# nested arrays: transpose and row sums
func run():
    let n = 100
    let m = [[(i * j) % 13 for j in range(n)] for i in range(n)]
    let s = 0
    for r in range(500):
        let t = []
        for j in range(n):
            let row = []
            for i in range(n):
                row.append(m[i][j])
            t.append(row)
        for i in range(n):
            s += t[i][(r + i) % n]
        m = t
    print(s)
run()
