# a tree-walking expression evaluator over tables
func build(d, seed):
    if d == 0:
        if seed % 3 == 0:
            return {op: "x"}
        return {op: "n", v: seed % 10}
    let ops = ["add", "sub", "mul"]
    return {op: ops[seed % 3], a: build(d - 1, (seed * 5 + 1) % 1009), b: build(d - 1, (seed * 7 + 3) % 1013)}
func ev(n, x):
    let op = n.op
    if op == "n":
        return n.v
    if op == "x":
        return x
    let a = ev(n.a, x)
    let b = ev(n.b, x)
    if op == "add":
        return (a + b) % 100003
    if op == "sub":
        return (a - b) % 100003
    return (a * b) % 100003
func run():
    let t = build(10, 1)
    let s = 0
    for x in range(3000):
        s = (s + ev(t, x)) % 100003
    print(s % 100003 >= 0, len(to_string(s)) > 0, ev(t, 0) == ev(t, 0))
run()
