# digit sums, happy numbers, harshad numbers
func dsum(n):
    let s = 0
    while n > 0:
        s += n % 10
        n = n // 10
    return s
func happy(n):
    while n != 1 and n != 4:
        let s = 0
        while n > 0:
            let d = n % 10
            s += d * d
            n = n // 10
        n = s
    return n == 1
func run():
    let a = 0
    let b = 0
    for i in range(1, 300000):
        if i % dsum(i) == 0:
            a += 1
        if happy(i):
            b += 1
    print(a, b)
run()
