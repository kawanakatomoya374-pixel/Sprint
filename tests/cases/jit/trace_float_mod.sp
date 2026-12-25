# floor division and modulo with floats, functions picked by a name, and an int beside a float in comparisons
func lcg(n):
    let x = 42.0
    let s = 0.0
    for i in range(n):
        x = (x * 1103515245.0 + 12345) % 2147483648.0
        s = (s + x % 7.5) % 1000000.0
    return [x, s]
print(lcg(20000))

func signs(n):
    let s = 0.0
    let t = 0.0
    for i in range(-n, n):
        let v = i * 0.375
        s += v % 3.25 + v % -2.75 + (-v) % 5
        t += (v // 1.5) * 0.5 + 7 // 0.5 - i // 2.5
    return [s, t]
print(signs(20000))

func upto(n, d):
    let s = 0.0
    for i in range(n):
        s += 10.5 % (d - i)
    return s
try:
    print(upto(3000, 2000.0))
catch e:
    print(e)

let calls = {"walk": 0, "run": 0, "rest": 0}
let table = {"walk": nil, "run": nil, "rest": nil}
func walk(o):
    calls["walk"] += 1
    o["n"] += 1
    if o["n"] > 9:
        o["n"] = 0
        o["s"] = "run"
func run(o):
    calls["run"] += 1
    o["n"] += 2
    if o["n"] > 9:
        o["n"] = 0
        o["s"] = "rest"
func rest(o):
    calls["rest"] += 1
    o["s"] = "walk"
table["walk"] = walk
table["run"] = run
table["rest"] = rest
let o = {"s": "walk", "n": 0}
func drive(n):
    for i in range(n):
        table[o["s"]](o)
drive(5000)
print(calls)
table["rest"] = walk        # another function under a name the trace knows
drive(5000)
print(calls, o)
o["s"] = "walks"[0:4]
drive(100)
print(calls, o)

func below(n, y):
    let m = 0
    for i in range(n):
        if y < i:
            m += 1
        y += 0.75
        if y > i:
            y = 0.5
    return [m, y]
print(below(9000, 0.25))
