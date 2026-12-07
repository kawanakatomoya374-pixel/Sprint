func f3(a, b, c):
    return a + b + c
func g(x, a, b):
    return x * 10 + a + b
func h(a, b, c):
    return a / b + c

let a3 = [1, 2, 3]
let acc = 0
for i in range(0, 3000):
    acc += f3(...a3)
    acc += g(i, ...[4, 5])
print(acc)

# the array is the last argument and is consumed: a mutated array is read at the call
let arr = [1, 1, 1]
let t = 0
for i in range(0, 3000):
    arr[0] = i
    t += f3(...arr)
print(t)

# wrong length / not an array / mixed element types leave compiled code and behave as in the interpreter
let msgs = []
for i in range(0, 3000):
    let bad = [1, 2]
    if i == 2999:
        try:
            f3(...bad)
        catch e:
            msgs.append("len")
        try:
            f3(...5)
        catch e:
            msgs.append("type")
print(msgs)

# error inside the callee, and the callee changing
let errs = 0
for i in range(0, 3000):
    try:
        acc += h(...[1, 0, 1])
    catch e:
        errs += 1
print(errs)
let fs = [f3, f3, f3]
let u = 0
for i in range(0, 3000):
    u += fs[i % 3](...a3)
print(u)

# recursion through spread
func sum_to(n, rest):
    if n == 0:
        return 0
    return n + sum_to(...[n - 1, rest])
print(sum_to(100, 0))

func inner(x, y):
    return x * y
func outer(n):
    let s = 0
    for i in range(0, n):
        s += inner(...[i, 2])
    return s
print(outer(4000))
