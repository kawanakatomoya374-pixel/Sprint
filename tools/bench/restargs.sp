func total(...xs):
    let s = 0
    for x in xs:
        s += x
    return s
func run():
    let s = 0
    for i in range(500000):
        s += total(i % 3, 2, 3, 4)
    print(s)
run()
