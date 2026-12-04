let total = 0
for n in range(2, 60000):
    let m = n
    let p = 2
    while p * p <= m:
        while m % p == 0:
            total += 1
            m = m // p
        p += 1
    if m > 1:
        total += 1
print(total)
