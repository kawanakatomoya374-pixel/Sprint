# exhaustive tic-tac-toe search
const LINES = [[0, 1, 2], [3, 4, 5], [6, 7, 8], [0, 3, 6], [1, 4, 7], [2, 5, 8], [0, 4, 8], [2, 4, 6]]
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func winner(b, p):
    for l in LINES:
        if b[l[0]] == p and b[l[1]] == p and b[l[2]] == p:
            return true
    return false
func search(b, p, depth):
    if winner(b, 3 - p):
        return depth - 10
    if depth == 9:
        return 0
    let best = -100
    for i in range(9):
        if b[i] == 0:
            b[i] = p
            let s = -search(b, 3 - p, depth + 1)
            b[i] = 0
            if s > best:
                best = s
    return best
func run():
    let b = fill(9, 0)
    print(search(b, 1, 0))
run()
