func run():
    let c = 0
    for i in range(10000000):
        if 100 < i % 1000 <= 700:
            c += 1
    print(c)
run()
