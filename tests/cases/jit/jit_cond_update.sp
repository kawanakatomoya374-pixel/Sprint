# conditional updates inside a hot loop: several stores in one guarded block, and a conditional integer local update
func seed(n):
    let s = 12345
    let a = []
    for i in range(n):
        s = (s * 1103515245 + 12345) % 2147483648
        a.append(s % 1000)
    return a

func scan(a, n):
    let m = 0
    let c = 0
    for i in range(n):
        let x = a[i]
        if x > m:
            m = x
        if x < 500:
            c = c + 1
    return m * 100000 + c

func both(a, b, c, n):
    let t = 0
    for i in range(n):
        let x = a[i]
        if x % 3 == 0:
            b[i] = x
            c[i] = x + 1
        else:
            t = t + 1
    return t

func countif(a, n):
    let best = 0
    let cnt = 0
    for i in range(n):
        let x = a[i]
        if x > best:
            best = x
            cnt = cnt + 1
    return best * 1000 + cnt

let n = 3000
let a = seed(n)
let r = 0
for k in range(40):
    r = r + scan(a, n)
print(r)
let b = []
let c = []
for i in range(n):
    b.append(-1)
    c.append(-2)
let t = 0
for k in range(40):
    t = t + both(a, b, c, n)
let sb = 0
let sc = 0
for i in range(n):
    sb = sb + b[i]
    sc = sc + c[i]
print(t, sb, sc)
let z = 0
for k in range(40):
    z = z + countif(a, n)
print(z)
