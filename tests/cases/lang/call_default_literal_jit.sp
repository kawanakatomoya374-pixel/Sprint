# literal default arguments: filled directly by the call, compiled callers and callees agree with the interpreter
func f(x, y = 10, z = "a", w = nil, v = true):
    let t = 1 if w == nil else 2
    return x + y + len(z) + t + (1 if v else 0)

func g(a, b = 2):
    func h():
        return a + b
    return h()

func nl(a, b = len("xyz")):
    return a + b

func rec(n, acc = 0):
    if n == 0:
        return acc
    return rec(n - 1, acc + n)

let s = 0
for i in range(3000):
    s += f(i)
    s += f(i, 1)
    s += f(i, 1, "bb")
    s += f(i, 1, "bb", 5)
    s += f(i, 1, "bb", 5, false)
    s += g(i) + g(i, 5)
    s += nl(i) + nl(i, 1)
print(s)
print(rec(100))
print(rec(100, 5))
