# towers of Hanoi moving disks between arrays held in an array
func move(p, n, a, b, c):
    if n == 0:
        return 0
    let k = move(p, n - 1, a, c, b)
    p[b].append(p[a].pop())
    return k + 1 + move(p, n - 1, c, b, a)
func run():
    let s = 0
    for r in range(20):
        let p = [[i for i in range(16, 0, -1)], [], []]
        s += move(p, 16, 0, 1, 2) + len(p[1])
    print(s)
run()
