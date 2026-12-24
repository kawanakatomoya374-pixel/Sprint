# a value stored before the variable holding it is advanced
class P:
    let x = 0
    let y = 0.0
func a(n):
    let p = P()
    let s = 0
    let i = 0
    while i < n:
        p.x = s
        i += 1
        s += 3
    print(p.x, s)
func b(n):
    let p = P()
    let s = 0.5
    for i in range(n):
        p.y = s
        s += 0.25
    print(p.y, s)
func c(n):
    let t = [0 for i in range(n + 1)]
    let i = 0
    let s = 7
    while i < n:
        t[i] = s
        s += 2
        i += 1
    print(t[0], t[1], t[n - 1], t[n], s)
func d(n):
    let t = [0 for i in range(n + 1)]
    for i in range(n):
        t[i] += 1
    let k = 1
    let i = 0
    while i < n:
        t[i] += k
        i += k
    print(t[0], t[1], t[n - 1], t[n])
func e(n):
    let t = [0 for i in range(n + 1)]
    for i in range(n):
        let k = i + 1
        while k <= n:
            t[k] += 1
            k += k & -k
    let bad = 0
    for i in range(1, n + 1):
        if t[i] != (i & -i):
            bad += 1
    print(n, bad)
for n in [10, 100, 1000, 30000]:
    a(n)
    b(n)
    c(n)
    d(n)
for n in range(20, 400, 37):
    e(n)
