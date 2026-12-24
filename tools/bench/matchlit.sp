# match statement: literals, ranges, alternatives
func classify(n):
    match n:
        case 0:
            return 1
        case 1 | 2 | 3:
            return 2
        case 4..9:
            return 3
        case 10..99:
            return 4
        case _:
            return 5
func run():
    let s = 0
    for i in range(10000000):
        s += classify(i % 128)
    print(s)
run()
