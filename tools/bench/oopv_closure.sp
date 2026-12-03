func make_counter(step):
    let n = 0
    func inc():
        n += step
        return n
    return inc
let cs = []
for i in range(8):
    cs.append(make_counter(i + 1))
let s = 0
for r in range(400000):
    for c in cs:
        s = (s + c()) % 1000003
print(s)
