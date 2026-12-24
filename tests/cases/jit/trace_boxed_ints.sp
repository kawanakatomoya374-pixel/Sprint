# a trace recorded on an array of numbers that is stored boxed (it once held a string) then runs on packed arrays, and the other way round
func total(l, n):
    let t = 0
    for r in range(len(l)):
        let row = l[r]
        for k in range(n):
            t += row[k]
    return t
func mk(v, boxed):
    let r = [v, v + 1, v + 2, v + 3]
    if boxed:
        let k = r[1]
        r[1] = "s"
        r[1] = k
    return r
for v in [1, 1.5]:
    let a = mk(v, false)
    let b = mk(v, true)
    print(total([b, a, b, a], 4), total([a, b, a, b], 4))
    let l = []
    for i in range(400):
        l.append(b if i % 3 == 0 else a)
    print(total(l, 4), total(l, 3))
let c = mk(1, false)
let d = mk(1, true)
for row in [d, c, d, c]:
    let u = 0
    for rep in range(30):
        for k in range(4):
            u += row[k]
    print(u)
