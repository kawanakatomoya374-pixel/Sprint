let memo = {}
memo[1] = 0
func clen(n):
    let v = memo[n] ?? -1
    if v >= 0:
        return v
    let r = 0
    if n % 2 == 0:
        r = 1 + clen(n // 2)
    else:
        r = 1 + clen(3 * n + 1)
    memo[n] = r
    return r
let best = 0
let bi = 0
for i in range(1, 200000):
    let l = clen(i)
    if l > best:
        best = l
        bi = i
print(bi, best)
