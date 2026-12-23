# count the ways and the fewest coins (dynamic programming)
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let coins = [1, 5, 10, 25, 50, 100]
    let total = 0
    for rep in range(150):
        let n = 50000
        let ways = fill((n + 1), 0)
        let best = fill((n + 1), 1000000)
        ways[0] = 1
        best[0] = 0
        for c in coins:
            for v in range(c, n + 1):
                ways[v] = (ways[v] + ways[v - c]) % 1000000007
                if best[v - c] + 1 < best[v]:
                    best[v] = best[v - c] + 1
        total = (total + ways[n] + best[n - rep]) % 1000000007
    print(total)
run()
