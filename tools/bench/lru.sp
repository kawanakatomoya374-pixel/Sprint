# LRU cache: a table plus a doubly linked list kept in arrays
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let cap = 1000
    let slot = {}
    let keys = fill(1001, 0)
    let vals = fill(1001, 0)
    let prev = fill(1001, 0)
    let nxt = fill(1001, 0)
    let used = 0
    let seed = 1
    let hits = 0
    let sum = 0
    for it in range(5000000):
        seed = (seed * 16807) % 2147483647
        let k = seed % 1500
        let s = slot[k]
        if s != nil:
            hits += 1
            sum += vals[s]
            nxt[prev[s]] = nxt[s]
            prev[nxt[s]] = prev[s]
        else:
            if used < cap:
                used += 1
                s = used
            else:
                s = prev[0]
                nxt[prev[s]] = nxt[s]
                prev[nxt[s]] = prev[s]
                delete(slot, keys[s])
            keys[s] = k
            vals[s] = k * 3
            slot[k] = s
        prev[s] = 0
        nxt[s] = nxt[0]
        prev[nxt[0]] = s
        nxt[0] = s
    print(hits, sum)
run()
