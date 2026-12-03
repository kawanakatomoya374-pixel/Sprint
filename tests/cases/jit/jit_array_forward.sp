func rec_float():
    let a = [1.0, 2.0, 3.0, 4.0, 5.0, 6.0]
    for i in range(1, 6):
        a[i] = a[i - 1] * 0.5 + a[i]
    return a[5]

func rec_int():
    let b = [1, 2, 3, 4, 5, 6, 7, 8]
    for r in range(300):
        for i in range(1, 8):
            b[i] = (b[i - 1] + b[i]) % 1000
    return b[7]

func rec_mixed():
    let c = [1, 2.5, 3, 4]
    for r in range(300):
        for i in range(1, 4):
            c[i] = c[i - 1] + c[i]
    return c[3]

func rec_start0():
    let d = [1, 2, 3]
    let t = 0
    for r in range(300):
        for i in range(0, 3):
            d[i] = d[i - 1 if i > 0 else 0] + 1
    return d[2]

print(rec_float())
print(rec_int())
print(rec_mixed())
print(rec_start0())
