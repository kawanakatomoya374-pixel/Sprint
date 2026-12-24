func run():
    let items = [1, 2.5, "a", [1], {k: 1}, true]
    let s = 0
    for r in range(200000):
        for v in items:
            let t = type(v)
            if t == "int":
                s += 1
            elif t == "float":
                s += 2
            elif t == "string":
                s += 3
            elif t == "array":
                s += 4
            else:
                s += 5
    print(s)
run()
