import math
func ints(n):
    let c = 0
    let flags = []
    for i in range(n):
        let a = i % 5
        let b = 2
        let lt = a < b
        let le = a <= b
        let eq = a == b
        let ne = a != b
        let nge = not (a >= b)
        if lt:
            c += 1
        if le:
            c += 10
        if eq:
            c += 100
        if ne:
            c += 1000
        if nge:
            c += 10000
        flags.append(lt)
    return [c, flags[0], flags[4]]

func floats(n):
    let nan = math.nan
    let c = 0
    for i in range(n):
        let x = 1.5 + (i % 3)
        let y = 2.5
        let lt = x < y
        let ge = x >= y
        let nlt = not (x < y)
        let nanlt = nan < x
        let nannlt = not (nan < x)
        if lt:
            c += 1
        if ge:
            c += 10
        if nlt:
            c += 100
        if nanlt:
            c += 1000
        if nannlt:
            c += 10000
    return c

print(ints(200), floats(200))
