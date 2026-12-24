# match on array and table patterns
func area(s):
    match s:
        case {kind: "circle", r: r}:
            return 3 * r * r
        case {kind: "rect", w: w, h: h}:
            return w * h
        case [a, b]:
            return a * b
        case [a, b, c]:
            return a + b + c
        case _:
            return 0
func run():
    let shapes = [{kind: "circle", r: 3}, {kind: "rect", w: 4, h: 5}, [2, 3], [1, 2, 3], 7]
    let s = 0
    for i in range(1500000):
        s += area(shapes[i % 5])
    print(s)
run()
