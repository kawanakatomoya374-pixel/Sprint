# list comprehensions with conditions and two loops
func run():
    let s = 0
    for r in range(3000):
        let a = [x * y for x in range(40) for y in range(40) if (x + y + r) % 3 == 0]
        s += len(a) + a[len(a) - 1]
    print(s)
run()
