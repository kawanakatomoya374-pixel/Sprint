func ways(memo, a, b):
    if a == 0 or b == 0:
        return 1
    let k = f"{a},{b}"
    let v = memo[k]
    if v != nil:
        return v
    let r = (ways(memo, a - 1, b) + ways(memo, a, b - 1)) % 1000003
    memo[k] = r
    return r
func run():
    let s = 0
    for i in range(20):
        let memo = {}
        s += ways(memo, 80, 80 + i)
    print(s)
run()
