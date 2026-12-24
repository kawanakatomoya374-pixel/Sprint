func run():
    let s = 0
    for i in range(20000):
        let j = 0
        while true:
            j += 1
            if j % 3 == 0:
                continue
            if j > 200:
                break
            s += j
    print(s)
run()
