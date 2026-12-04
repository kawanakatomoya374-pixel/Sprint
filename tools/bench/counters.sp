func make(step):
    let c = 0
    func inner():
        c += step
        return c
    return inner
let fs = []
for i in range(8):
    fs.append(make(i + 1))
let s = 0
for r in range(400000):
    for f in fs:
        s += f() % 7
print(s)
