# nested loops with flags, for-else and while-else
func run():
    let c = 0
    for r in range(200):
        for n in range(2, 6000):
            let i = 2
            while i * i <= n:
                if n % i == 0:
                    break
                i += 1
            else:
                c += 1
    print(c)
run()
