# for k, v in table
func run():
    let t = {}
    for i in range(1000):
        t[f"k{i}"] = i
    let s = 0
    for r in range(300):
        for k, v in t:
            s += v + len(k)
    print(s)
run()
