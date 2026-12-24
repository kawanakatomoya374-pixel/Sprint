# loop-carried values kept in their slots, and a store whose check fails at the end of the iteration
func f(a, n):
    let b = 1
    let c = 2
    let d = 3
    let e = 4
    let g = 5
    let h = 6
    let k = 7
    let l = 8
    let m = 9
    let o = 10
    let j = 0
    try:
        for i in range(n):
            b += 1
            c += b & 3
            d += c & 5
            e += d & 7
            g += e & 9
            h += g & 11
            k += h & 13
            l += k & 15
            m += l & 17
            o += m & 19
            a[j] = i
            j += 1
    catch er:
        print(er.message)
    print(b, c, d, e, g, h, k, l, m, o, j)
for r in range(6):
    let a = [0 for i in range(300 + r)]
    f(a, 1000)
    print(a[299])
func g(a, n):
    let b = 1
    let c = 2
    let d = 3
    let e = 4
    let g = 5
    let h = 6
    let k = 7
    let l = 8
    let m = 9
    let o = 10
    let j = 9223372036854775807 - 400
    try:
        for i in range(n):
            b += 1
            c += b & 3
            d += c & 5
            e += d & 7
            g += e & 9
            h += g & 11
            k += h & 13
            l += k & 15
            m += l & 17
            o += m & 19
            a[i & 255] = i
            j += 1
    catch er:
        print(er.message)
    print(b, c, d, e, g, h, k, l, m, o, j)
for r in range(6):
    let a = [0 for i in range(300 + r)]
    g(a, 1000)
    print(a[20])
