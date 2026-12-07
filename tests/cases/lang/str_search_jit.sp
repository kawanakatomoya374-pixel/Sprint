# starts_with / ends_with / contains / find in hot loops: compiled helpers agree with the interpreter, errors are still reported
func run(s, a, b, c, d, n):
    let acc = 0
    for i in range(n):
        if s.starts_with(a):
            acc += 1
        if s.ends_with(b):
            acc += 10
        if s.contains(c):
            acc += 100
        acc += s.find(d) * 1000
    return acc

let s = "  hello, world, hello sprint  "
print(run(s, "  he", "t  ", "sprint", "world", 500))
print(run(s, "", "", "", "", 500))
print(run(s, "x", "x", "x", "x", 500))
print(run(s, s, s, s, s, 500))
print(run(s, s .. "a", "a" .. s, s .. s, "é", 500))
print(run("héllo wörld", "hé", "ld", "ö", "w", 500))
print(run("", "", "", "", "", 500))
try:
    print(run(s, 1, "x", "x", "x", 500))
catch e:
    print("error", e)
try:
    print(run(s, "a", "b", nil, "x", 500))
catch e:
    print("error", e)
