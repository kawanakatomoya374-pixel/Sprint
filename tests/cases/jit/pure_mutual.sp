# recursive integer / bool functions that call each other: native code for the whole group, with the interpreter's results and errors
func is_even(n):
    if n == 0:
        return true
    return is_odd(n - 1)
func is_odd(n):
    if n == 0:
        return false
    return is_even(n - 1)
func ack(m, n):
    if m == 0:
        return n + 1
    if n == 0:
        return ack(m - 1, 1)
    return ack(m - 1, ack(m, n - 1))
func fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)
# different parameter counts, a tail call between them, arguments that swap
func f1(n):
    if n <= 0:
        return 7
    return f2(n - 1, n)
func f2(a, b):
    if a > b:
        return f1(a - 3)
    return f3(b, a, 1) + 1
func f3(a, b, c):
    if a <= 0:
        return b - c
    if c > 3:
        return f1(a - 2)
    return f3(b - 1, a - 1, c + 1)
# Hofstadter's sequences: calls inside calls
func hf(n):
    if n == 0:
        return 1
    return n - hm(hf(n - 1))
func hm(n):
    if n == 0:
        return 0
    return n - hf(hm(n - 1))
# bools as values and conditions
func same(a, b):
    if a == b:
        return true
    if a < b:
        return false
    return not differs(a - 1, b)
func differs(a, b):
    if same(a, b):
        return false
    return a != b
func small(n):
    return n < 5
func walk(n):
    if small(n):
        return n
    if not small(n - 3):
        return walk(n - 2) + 1
    return walk(n - 1)
# returns an int or a bool: not for the native code
func mixed(n):
    if n == 0:
        return true
    if n == 1:
        return 5
    return mixed(n - 2)
func grow(n, x):
    if n == 0:
        return x
    return grow2(n - 1, x * 3)
func grow2(n, x):
    if n == 0:
        return x
    return grow(n - 1, x + 1)
func deep(n):
    if n == 0:
        return 0
    return deep2(n - 1)
func deep2(n):
    if n == 0:
        return 1
    return deep(n - 1)

func run():
    let c = 0
    for i in range(3000):
        if is_even(i % 90):
            c += 1
        if not is_odd(i % 7):
            c += 100
    print(c, is_even(4), is_even(5), type(is_even(6)))
    let s = [0, 0, 0, 0, 0, 0, 0]
    for i in range(60):
        s[0] += ack(2, i % 20)
        s[1] += fib(i % 15)
        s[2] += f1(i)
        s[3] += hf(i % 25) * 100 + hm(i % 25)
        if same(i % 13, i % 11):
            s[4] += 1
        s[5] += walk(i)
    print(s)
    print(mixed(10), mixed(11), [mixed(i) for i in range(4)])
    print([grow(i, 1) for i in range(30)])
    print(is_even(3.0), is_even(9))
run()
func try_it(f):
    try:
        print(f())
    catch e:
        print(e.kind, e.message)
for i in range(3):
    try_it(() => grow(90, 1))          # overflow in the native code: the interpreter raises
    try_it(() => is_even("a"))
print([deep(i) for i in range(60)][50 : 60])
print(deep(3000), deep(3001))
