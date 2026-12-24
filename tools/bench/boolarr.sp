# arrays of booleans: light switches
func run():
    let n = 2000
    let on = [false for i in range(n + 1)]
    for r in range(150):
        for step in range(1, n + 1):
            for i in range(step, n + 1, step):
                on[i] = not on[i]
    let c = 0
    let lights = [true if i % 3 == 0 else false for i in range(1000)]
    for r in range(8000):
        for i in range(1000):
            if lights[i]:
                c += 1
    for v in on:
        if v:
            c += 1
    print(c)
run()
