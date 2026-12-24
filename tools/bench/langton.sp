# Langton's ant on a grid of booleans, wrapping
func run():
    let n = 128
    let g = [[false for i in range(n)] for j in range(n)]
    let dx = [0, 1, 0, -1]
    let dy = [-1, 0, 1, 0]
    let x = 64
    let y = 64
    let d = 0
    for i in range(3000000):
        let row = g[y]
        if row[x]:
            d = (d + 3) % 4
            row[x] = false
        else:
            d = (d + 1) % 4
            row[x] = true
        x = (x + dx[d]) % n
        y = (y + dy[d]) % n
    let c = 0
    for row in g:
        for v in row:
            if v:
                c += 1
    print(c, x, y)
run()
