# multiple assignment and destructuring
func pair(i):
    return [i % 100, i % 37]
func run():
    let a = 0
    let b = 1
    let s = 0
    for i in range(5000000):
        let [x, y] = pair(i)
        a, b = b, (a + x + y) % 10007
        s += a
    print(a, b, s)
run()
