func run():
    let s = 0
    for r in range(3000):
        outer: for i in range(50):
            for j in range(50):
                if j > i:
                    continue outer
                s += j
    print(s)
run()
