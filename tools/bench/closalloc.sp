# closures created in a loop and called once
func adder(k):
    return x => x + k
func run():
    let s = 0
    for i in range(600000):
        let f = adder(i)
        s += f(1)
    print(s)
run()
