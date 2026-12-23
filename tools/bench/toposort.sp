# Kahn's topological sort of random DAGs
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let seed = 13
    let check = 0
    for rep in range(150):
        let n = 5000
        let adj = []
        let deg = fill(n, 0)
        for i in range(n):
            adj.append([])
        for e in range(15000):
            seed = (seed * 16807) % 2147483647
            let a = seed % (n - 1)
            seed = (seed * 16807) % 2147483647
            let b = a + 1 + seed % (n - a - 1)
            adj[a].append(b)
            deg[b] += 1
        let q = []
        for i in range(n):
            if deg[i] == 0:
                q.append(i)
        let h = 0
        while h < len(q):
            let v = q[h]
            h += 1
            for w in adj[v]:
                deg[w] -= 1
                if deg[w] == 0:
                    q.append(w)
        check = (check * 31 + q[n // 2] + len(q)) % 1000003
    print(check)
run()
