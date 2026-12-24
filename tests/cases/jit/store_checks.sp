# The checks of the array writes of an iteration are made at its end; when one fails there (an array changed its layout or got shorter), the
# iteration starts again from its first state: the accumulators must not have been updated yet, wherever they live. (Found by
# tools/jitfuzz_stores.py.)
func reg(n, b, a, x):
    let M = [[1, 2, 3], [2, 3, 4], [3, 4, 5]]
    let q = [1, 2, 3]
    let res = []
    let s0 = 0.0
    try:
        for i in range(n):
            if i == 150:
                M[b][2] = 0.5
            M[b][i % 3] = b
            s0 += x
    catch e:
        res.append(e.kind)
    return [res, s0, M, q, len(a), a[0], a[60]]
let a0 = [k for k in range(300)]
for z in range(3):
    print(reg(300, 2, a0, 0.5))
func reg2(n, b, a, x):
    let M = [[1, 2, 3], [2, 3, 4], [3, 4, 5]]
    let q = [1, 2, 3]
    let res = []
    let s0 = 0
    try:
        for i in range(n):
            if i == 150:
                M[b][2] = 0.5
            M[b][i % 3] = i % 7
            s0 -= b
    catch e:
        res.append(e.kind)
    return [res, s0, M, q, len(a), a[0], a[60]]
let a1 = [k for k in range(151)]
for z in range(3):
    print(reg2(300, 2, a1, 0.5))
func slot(n, b, a, x):
    let M = [[1, 2, 3], [2, 3, 4], [3, 4, 5]]
    let q = [1, 2, 3]
    let res = []
    let s0 = 0
    try:
        for i in range(n):
            if i == 150:
                M[b] = [1.5, 2.5, 3.5]
            a[i // 2] = x
            M[b][1] = i
            M[b][1] = i % 7
            s0 -= i
    catch e:
        res.append(e.kind)
    return [res, s0, M, q, len(a), a[0], a[60]]
let a2 = [k for k in range(300)]
for z in range(3):
    print(slot(300, 2, a2, 0.5))
func slot2(n, b, a, x):
    let M = [[1, 2, 3], [2, 3, 4], [3, 4, 5]]
    let q = [1, 2, 3]
    let res = []
    let s0 = 0
    try:
        for i in range(n):
            if i == 150:
                M[b] = [1.5, 2.5, 3.5]
            M[b][1] = i
            s0 += i
            a[i] = i
            a[i // 2] = i % 7
    catch e:
        res.append(e.kind)
    return [res, s0, M, q, len(a), a[0], a[60]]
let a3 = [k for k in range(300)]
for z in range(3):
    print(slot2(300, 2, a3, 0.5))
