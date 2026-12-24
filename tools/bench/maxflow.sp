# Edmonds-Karp on a dense capacity matrix
func run():
    let n = 30
    let total = 0
    for r in range(250):
        let cap = [[(i * 7 + j * 13 + r) % 11 if i != j and (i + j) % 3 != 0 else 0 for j in range(n)] for i in range(n)]
        let flow = 0
        while true:
            let par = [-1 for i in range(n)]
            par[0] = 0
            let q = [0]
            let h = 0
            while h < len(q) and par[n - 1] < 0:
                let u = q[h]
                h += 1
                for v in range(n):
                    if par[v] < 0 and cap[u][v] > 0:
                        par[v] = u
                        q.append(v)
            if par[n - 1] < 0:
                break
            let f = 1000000
            let v = n - 1
            while v != 0:
                let u = par[v]
                if cap[u][v] < f:
                    f = cap[u][v]
                v = u
            v = n - 1
            while v != 0:
                let u = par[v]
                cap[u][v] -= f
                cap[v][u] += f
                v = u
            flow += f
        total += flow
    print(total)
run()
