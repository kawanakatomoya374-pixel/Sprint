# A* on a grid with a binary heap of [cost, cell]
func push(h, c, v):
    h.append([c, v])
    let i = len(h) - 1
    while i > 0:
        let p = (i - 1) // 2
        if h[p][0] <= h[i][0]:
            break
        let t = h[p]
        h[p] = h[i]
        h[i] = t
        i = p
func pop(h):
    let top = h[0]
    let last = h.pop()
    let n = len(h)
    if n > 0:
        h[0] = last
        let i = 0
        while true:
            let l = 2 * i + 1
            if l >= n:
                break
            if l + 1 < n and h[l + 1][0] < h[l][0]:
                l += 1
            if h[i][0] <= h[l][0]:
                break
            let t = h[l]
            h[l] = h[i]
            h[i] = t
            i = l
    return top
func run():
    let w = 60
    let wall = [(x * 7 + y * 13 + x * y) % 5 == 0 for y in range(w) for x in range(w)]
    wall[0] = false
    wall[w * w - 1] = false
    let total = 0
    for r in range(200):
        let dist = [1000000 for i in range(w * w)]
        let h = []
        dist[0] = 0
        push(h, 0, 0)
        while len(h) > 0:
            let [f, c] = pop(h)
            if c == w * w - 1:
                break
            let x = c % w
            let y = c // w
            let g = dist[c] + 1
            for d in range(4):
                let nx = x + (1 if d == 0 else (-1 if d == 1 else 0))
                let ny = y + (1 if d == 2 else (-1 if d == 3 else 0))
                if nx < 0 or ny < 0 or nx >= w or ny >= w:
                    continue
                let m = ny * w + nx
                if wall[m] or g >= dist[m]:
                    continue
                dist[m] = g
                push(h, g + (w - 1 - nx) + (w - 1 - ny), m)
        total += dist[w * w - 1]
    print(total)
run()
