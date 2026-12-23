func divmod(a, b):
    return [a // b, a % b]
func run():
    let s = 0
    for i in range(2000000):
        let [q, r] = divmod(i, 7)
        s += q + r
    print(s)
run()
