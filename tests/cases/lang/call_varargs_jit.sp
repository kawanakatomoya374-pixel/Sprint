func cnt(...r):
    return len(r)
func head(a, b, ...r):
    return a * 100 + b * 10 + len(r)
func total(...r):
    let s = 0
    for x in r:
        s += x
    return s
func keep(...r):
    return r
func boom(x, ...r):
    return x / r[0]

let t = 0
for i in range(0, 3000):
    t += cnt(i, 1, 2)
    t += cnt()
    t += head(1, 2)
    t += head(1, 2, 3, 4, 5)
    t += total(i, 1, 2, 3)
print(t)

# the rest array is a fresh array each call and survives the call
let saved = []
for i in range(0, 3000):
    let r = keep(i, i + 1)
    r.append(99)
    if i % 1000 == 0:
        saved.append(r)
print(saved)

# errors in the callee, and too few arguments for the fixed parameters
let errs = 0
for i in range(0, 3000):
    try:
        boom(1, 0)
    catch e:
        errs += 1
print(errs)
let few = 0
for i in range(0, 3000):
    try:
        head(1)
    catch e:
        few += 1
print(few)

# recursion through a rest function, and a loop inside a function unit
func depth(n, ...r):
    if n == 0:
        return len(r)
    return depth(n - 1, n, n)
print(depth(200))
func run(n):
    let s = 0
    for i in range(0, n):
        s += total(i, i, i)
    return s
print(run(4000))
