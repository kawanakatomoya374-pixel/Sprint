# ?? and ??= on a table of options
func run():
    let opts = [{a: 1}, {b: 2}, {a: 3, c: 4}, {}]
    let s = 0
    for i in range(4000000):
        let o = opts[i % 4]
        s += (o.a ?? 10) + (o.b ?? 20) + (o.c ?? o.a ?? 30)
    print(s)
run()
