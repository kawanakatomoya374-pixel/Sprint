func isqrt(n):
    if n < 2:
        return n
    let x = n
    let y = (x + 1) // 2
    while y < x:
        x = y
        y = (x + n // x) // 2
    return x
let s = 0
for i in range(1, 400000):
    s += isqrt(i * 997)
print(s)
