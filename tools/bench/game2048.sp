# sliding and merging rows of a 4x4 board
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func slide(b, at, step):
    let out = [0, 0, 0, 0]
    let n = 0
    let last = 0
    let score = 0
    for i in range(4):
        let v = b[at + i * step]
        if v != 0:
            if v == last:
                out[n - 1] = v * 2
                score += v * 2
                last = 0
            else:
                out[n] = v
                n += 1
                last = v
    for i in range(4):
        b[at + i * step] = out[i]
    return score
func run():
    let seed = 7
    let score = 0
    for game in range(2000):
        let b = fill(16, 0)
        for turn in range(200):
            let empty = []
            for i in range(16):
                if b[i] == 0:
                    empty.append(i)
            if len(empty) == 0:
                break
            seed = (seed * 16807) % 2147483647
            b[empty[seed % len(empty)]] = 2
            let d = turn % 4
            for r in range(4):
                if d == 0:
                    score += slide(b, r * 4, 1)
                elif d == 1:
                    score += slide(b, r, 4)
                elif d == 2:
                    score += slide(b, r * 4 + 3, -1)
                else:
                    score += slide(b, r + 12, -4)
    print(score)
run()
