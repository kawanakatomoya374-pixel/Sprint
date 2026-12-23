# boolean-heavy conditions
func run():
    let s = 0
    for i in range(5000000):
        let a = i % 2 == 0
        let b = i % 3 == 0
        let c = i % 5 == 0
        if (a and not b) or (c and b):
            s += 1
        elif a or b or c:
            s += 2
        if 10 < i % 100 < 20:
            s += 3
    print(s)
run()
