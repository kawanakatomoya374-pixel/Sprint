func gcd(a, b):
    while b != 0:
        let t = a % b
        a = b
        b = t
    return a
let s = 0
for i in range(1, 1500):
    for j in range(1, 1500):
        s += gcd(i, j)
print(s)
