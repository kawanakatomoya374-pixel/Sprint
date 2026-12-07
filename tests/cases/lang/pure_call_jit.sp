func fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)
func depth(n):
    if n == 0:
        return 0
    return 1 + depth(n - 1)
func fact(n):
    if n < 2:
        return 1
    return n * fact(n - 1)

func loop_fib():
    let acc = 0
    for i in range(0, 3000):
        acc += fib(12)
    return acc
func loop_depth():
    let acc = 0
    for i in range(0, 3000):
        acc += depth(100)
    return acc
# overflow inside the native version: the interpreter repeats the call and raises it
func overflow():
    let acc = 0
    try:
        for i in range(0, 3000):
            acc += fact(15 + i % 10)
    catch e:
        return ["overflow", acc]
    return acc
# the argument stops being an int
func mixed():
    let acc = 0
    for i in range(0, 3000):
        let n = 10
        if i == 2999:
            n = 10.0
        acc += fib(n)
    return acc
print(loop_fib())
print(loop_depth())
print(overflow())
print(mixed())
