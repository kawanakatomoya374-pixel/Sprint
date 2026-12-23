# backtracking: permutations with a used-set
func permute(n, used, cur):
    if len(cur) == n:
        return cur[0] * 10 + cur[n - 1]
    let s = 0
    for i in range(n):
        if not used[i]:
            used[i] = true
            cur.append(i)
            s += permute(n, used, cur)
            cur.pop()
            used[i] = false
    return s
func run():
    let t = 0
    for r in range(5):
        let used = [false for i in range(8)]
        t += permute(8, used, [])
    print(t)
run()
