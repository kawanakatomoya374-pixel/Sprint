# Huffman code lengths with a binary heap
func push(h, w, id):
    h.append([w, id])
    let i = len(h) - 1
    while i > 0:
        let p = (i - 1) // 2
        if h[p][0] <= h[i][0]:
            break
        h[p], h[i] = h[i], h[p]
        i = p
func pop(h):
    let top = h[0]
    let last = h.pop()
    let n = len(h)
    if n > 0:
        h[0] = last
        let i = 0
        while true:
            let c = i * 2 + 1
            if c >= n:
                break
            if c + 1 < n and h[c + 1][0] < h[c][0]:
                c += 1
            if h[i][0] <= h[c][0]:
                break
            h[i], h[c] = h[c], h[i]
            i = c
    return top
func run():
    let seed = 3
    let total = 0
    for rep in range(2000):
        let h = []
        for s in range(256):
            seed = (seed * 16807) % 2147483647
            push(h, seed % 10000 + 1, s)
        let cost = 0
        let next_id = 256
        while len(h) > 1:
            let a = pop(h)
            let b = pop(h)
            cost += a[0] + b[0]
            push(h, a[0] + b[0], next_id)
            next_id += 1
        total += cost
    print(total)
run()
