# permutations by recursion, copying arrays
func perms(items):
    if len(items) <= 1:
        return [items]
    let out = []
    for i in range(len(items)):
        let rest = items[0:i] + items[i + 1:]
        for p in perms(rest):
            out.append([items[i]] + p)
    return out
func run():
    let s = 0
    for r in range(12):
        let ps = perms([1, 2, 3, 4, 5, 6, 7])
        for p in ps:
            s += p[0] * p[6]
    print(s)
run()
