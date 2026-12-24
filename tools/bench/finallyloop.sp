func run():
    let s = 0
    let n = 0
    for i in range(1000000):
        try:
            s += i % 3
        finally:
            n += 1
    print(s, n)
run()
