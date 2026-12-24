# a loop that is often left in the middle of an iteration while its path is being recorded
func run():
    let s = 0
    for r in range(60):
        outer: for i in range(30):
            for j in range(30):
                if j > i:
                    continue outer
                s += j
            s += 1000
    print(s)
    let n = 0
    for r in range(500):
        for j in range(1000):
            if j * 7 % 5 == r % 5 and j > 2:
                n += j
                break
    print(n)
run()
