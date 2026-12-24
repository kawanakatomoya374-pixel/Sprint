# rest parameters and spread calls
func total(...xs):
    let s = 0
    for x in xs:
        s += x
    return s
func pass_on(...xs):
    return total(...xs)
func run():
    let s = 0
    for i in range(2000000):
        s += pass_on(i, 1, 2, 3, 4)
    print(s)
run()
