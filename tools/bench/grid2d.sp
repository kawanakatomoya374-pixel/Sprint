# 2D grid: heat diffusion on arrays of arrays (integers)
func run():
    let n = 80
    let g = [[(x * y) % 100 for x in range(n)] for y in range(n)]
    let h = [[0 for x in range(n)] for y in range(n)]
    for it in range(1200):
        for y in range(1, n - 1):
            for x in range(1, n - 1):
                h[y][x] = (g[y - 1][x] + g[y + 1][x] + g[y][x - 1] + g[y][x + 1]) // 4 + 1
        g, h = h, g
    let s = 0
    for row in g:
        for v in row:
            s += v
    print(s)
run()
