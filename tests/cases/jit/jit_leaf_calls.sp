func add3(a, b, c):
    return a * b + c

func between(x, lo, hi):
    return x >= lo and x <= hi

func big(a, b):
    return a * b

func sq(a):
    return a * a - 1

func run(n):
    let s = 0
    let cnt = 0
    for i in range(n):
        s += add3(i, 3, 7) + sq(i % 10)
        if between(i % 20, 5, 9):
            cnt += 1
    return [s, cnt]

print(run(3000))
let w = 0
for i in range(2000):
    try:
        let a = 3037000499 + (i % 2)
        w += big(a, a) // 1000000000000000
    catch e:
        w += 1000
print(w)

func ovf(a, b, c):
    return a * b > c and b > 0

let z = 0
for i in range(3000):
    let a = 3037000499 + (i % 2)
    try:
        if ovf(a, a, 5):
            z += 1
    catch e:
        z += 1000
print(z)
