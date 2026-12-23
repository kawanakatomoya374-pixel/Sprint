import math
let t = []
for n in [0, 1, 3, 15, 16, 17, 31, 32, 33, 1000, 4099]:
    let a = [math.sin(i * 1.0) * 1000.0 for i in range(n)]
    let b = [math.cos(i * 0.7) / 3.0 for i in range(n)]
    print(n, math.dot(a, b))
    let m = [i for i in range(n)]
    print(math.dot(m, b), math.dot(m, m))
    if n > 2:
        let x = a.copy()
        x[1] = 2
        print(math.dot(x, b))
for bad in [[[1.0], [1.0, 2.0]], [[1.0, "a"], [1.0, 2.0]], [1, [1.0]]]:
    try:
        math.dot(bad[0], bad[1])
    catch e:
        print(e.kind, e.message)
