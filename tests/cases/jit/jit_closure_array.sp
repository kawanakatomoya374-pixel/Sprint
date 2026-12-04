func make_counter(step):
    let c = 0
    func inner():
        c += step
        return c
    return inner

func make_scaler(k):
    let n = 0
    func inner():
        n += 1
        return n * k
    return inner

let fs = []
for i in range(16):
    fs.append(make_counter(i + 1))
let total = 0
for r in range(3000):
    for f in fs:
        total += f() % 7
print(total)

# a second prototype appears after the loop is hot: the prototype guard must leave the trace
let gs = []
for i in range(12):
    gs.append(make_counter(2))
let t2 = 0
for r in range(3000):
    if r == 2000:
        gs[5] = make_scaler(3)
    for g in gs:
        t2 += g() % 11
print(t2)
