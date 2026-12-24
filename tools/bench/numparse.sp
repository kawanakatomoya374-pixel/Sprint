# numbers to strings and back
func run():
    let s = 0
    for i in range(400000):
        let t = to_string(i * 7)
        s += to_int(t) % 1000
    let f = 0.0
    for i in range(200000):
        f += to_float(to_string(i) .. ".5")
    print(s, f)
run()
