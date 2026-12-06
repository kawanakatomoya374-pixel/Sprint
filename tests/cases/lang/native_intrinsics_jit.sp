# len / type / to_int in hot loops: compiled inline, guarded, and the interpreter still reports errors
func lens(x, n):
    let acc = 0
    for i in range(n):
        acc += len(x)
    return acc
print(lens("hello", 3000), lens("héllo wörld", 3000), lens("", 3000))
print(lens([1, 2, 3], 3000), lens({"a": 1, "b": 2}, 3000))   # the same site sees other containers

func toi(f, n):
    let acc = 0
    for i in range(n):
        acc += to_int(f + i * 0.5)
    return acc
print(toi(0.25, 3000), toi(-7.75, 3000), toi(1e12, 3000))
try:
    print(toi(1e300, 3000))
catch e:
    print("error:", e.message)
try:
    print(toi(9223372036854775000.0, 3000))
catch e:
    print("error:", e.message)
try:
    print(toi(0.0 / 0.0, 3000))
catch e:
    print("error:", e.message)

func kinds(n):
    let a = 0
    let b = 0
    let c = 0
    for i in range(n):
        if type(i) == "int":
            a += 1
        if type(i * 0.5) == "float":
            b += 1
        if type(i < 5) == "bool":
            c += 1
    return [a, b, c]
print(kinds(3000))
let last = ""
for i in range(2000):
    last = type(i)
print(last)

func tcmp(n):
    let a = 0
    let b = 0
    let c = 0
    let d = 0
    for i in range(n):
        if type(i) == "float":
            a += 1
        if type(i) != "int":
            b += 1
        if type(i) != "float":
            c += 1
        let ok = type(i * 1.5) == "float"
        if ok:
            d += 1
    return [a, b, c, d]
print(tcmp(3000))
