# numeric integration with a function argument
from math import sin
func simpson(f, a, b, n):
    let h = (b - a) / n
    let s = f(a) + f(b)
    for i in range(1, n):
        s += f(a + i * h) * (4 if i % 2 == 1 else 2)
    return s * h / 3
func run():
    let t = 0.0
    for r in range(600):
        t += simpson(x => x * x * x - x, 0.0, 2.0, 2000)
        t += simpson(x => 1.0 / (1.0 + x * x), 0.0, 1.0, 2000)
        t += simpson(x => sin(x), 0.0, 3.0, 2000)
    print(t)
run()
