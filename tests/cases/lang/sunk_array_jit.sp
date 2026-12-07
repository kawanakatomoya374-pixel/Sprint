func mk(x):
    return [x, x + 1, x + 2]
func pair(x, y):
    return [x * y, x - y]

func ints():
    let acc = 0
    for i in range(0, 300000):
        let a = [i, i + 1, i + 2]
        acc += a[1] + len(a) + a[2]
    return acc

func mixed():
    let acc = 0
    let f = 0.5
    for i in range(0, 300000):
        let b = [f, i * 2, i > 5]
        acc += b[1]
        if b[2]:
            acc += 1
        f = b[0] + 0.25
    return [acc, f]

func through_calls():
    let acc = 0
    for i in range(0, 300000):
        let p = mk(i)
        let q = pair(i, 3)
        acc += p[0] + p[2] + q[0] - q[1]
    return acc

# an array that is stored to, indexed by a variable, kept or leaked is still an ordinary array
func real_arrays():
    let acc = 0
    let kept = []
    let last = nil
    for i in range(0, 300000):
        let c = [i, 1]
        c[0] = 5
        acc += c[0]
        let d = [i, 2]
        let j = i % 2
        acc += d[j]
        let e = [i, 3]
        if i % 100000 == 0:
            kept.append(e)
        last = [i, i]
    return [acc, kept, last]

# overflow in the middle of an iteration: the iteration is repeated by the interpreter
func overflow():
    let big = 9223372036854775800
    let z = 0
    try:
        for i in range(0, 40):
            let w = [big, i]
            z = w[0] + w[1] - w[1]
            big += 1
    catch e:
        return ["overflow", z, big]
    return [z, big]

func ovf_late():
    let big = 9223372036854000000
    let z = 0
    try:
        for i in range(0, 300000):
            let w = [big, i]
            big += 3000
            z = w[0] + w[1] - w[1]
    catch e:
        return ["overflow", z, big]
    return [z, big]

# an out of range constant index is an error
func out_of_range():
    let n = 0
    try:
        for i in range(0, 300000):
            let r = [i]
            if i == 299999:
                n += r[1]
            else:
                n += r[0]
    catch e:
        return ["range", n]
    return n

print(ints())
print(mixed())
print(through_calls())
print(real_arrays())
print(overflow())
print(ovf_late())
print(out_of_range())
