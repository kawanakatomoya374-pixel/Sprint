func run(a, n):
    let s0 = 0.0
    let s1 = 0.0
    let s2 = 0.0
    let s3 = 0.0
    let s4 = 0.0
    let s5 = 0.0
    let s6 = 0.0
    let s7 = 0.0
    let s8 = 0.0
    let s9 = 0.0
    let s10 = 0.0
    let s11 = 0.0
    let s12 = 0.0
    let s13 = 0.0
    let s14 = 0.0
    let s15 = 0.0
    let s16 = 0.0
    let s17 = 0.0
    for r in range(2000):
        for i in range(n):
            let x = a[i] * 0.5
            s0 += x
            s1 += x * x
            s2 += x * 3.0
            s3 += x - 1.0
            s4 += x * x * x
            s5 += x / 2.0
            s6 += x + s0 * 0.0001
            s7 += x * 0.25
            s8 += x + 1.5
            s9 += x * 1.5
            s10 += x - 2.5
            s11 += x * 0.125
            s12 += x * x * 0.5
            s13 += x + 7.0
            s14 += x * 2.0
            s15 += x - 0.5
            s16 += x * 9.0
            s17 += x + s16 * 0.00001
    return s0 + s1 + s2 + s3 + s4 + s5 + s6 + s7 + s8 + s9 + s10 + s11 + s12 + s13 + s14 + s15 + s16 + s17
let arr = [0.0, 0.0]
for i in range(2, 500):
    arr += [i * 0.01]
print(run(arr, 500))
