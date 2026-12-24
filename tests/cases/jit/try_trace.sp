# try blocks inside hot loops: thrown in this function, in a callee, by an operation; finally; stores before the throw; nesting; break out
func check(i, m):
    if i % m == m - 1:
        throw error("Bad", "boom " .. i)
    return i % 7
func guarded(i):
    try:
        return check(i, 50)
    catch e:
        return -1
func run():
    let s = 0
    let n = 0
    let last = ""
    for i in range(3000):
        try:
            s += check(i, 100)
        catch e:
            n += 1
            last = e.message
    print(s, n, last)
    let a = [0, 0, 0, 0]
    let k = 0
    for i in range(2000):
        try:
            a[i % 4] += 1
            k += a[(i % 401) // 100]
            a[0] = a[0] + 1
        catch e:
            n += 1
        finally:
            a[3] += 1
    print(a, k, n)
    let g = 0
    for i in range(1000):
        g += guarded(i)
    print(g)
    let d = 0
    for i in range(1000):
        try:
            try:
                d += 100 // (i % 37)
            catch e:
                d -= 1
                if i % 74 == 0:
                    throw e
        catch f:
            d += 10000
        finally:
            d += 1
    print(d)
    let big = 9223372036854775000
    let of = 0
    for i in range(1000):
        try:
            let x = big + i
            of += x % 3
        catch e:
            of += 100
    print(of)
    let b = 0
    for r in range(100):
        for i in range(100):
            try:
                if i == r % 60 + 20:
                    break
                b += i
            finally:
                b += 1
    print(b)
run()
