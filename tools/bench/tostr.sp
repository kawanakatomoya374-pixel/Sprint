# number <-> string conversion
func run():
    let s = 0
    for i in range(300000):
        let t = to_string(i * 3)
        s += to_int(t) % 10 + len(t)
    print(s)
run()
