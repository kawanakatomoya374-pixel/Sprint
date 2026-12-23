func run():
    let words = [f"w{(i * 7919) % 1000}" for i in range(1000)]
    let n = 0
    for r in range(200):
        for i in range(999):
            if words[i] < words[i + 1]:
                n += 1
            if words[i] == words[0]:
                n += 1
    print(n)
run()
