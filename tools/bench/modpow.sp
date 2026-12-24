# modular exponentiation and matrix powers (small moduli, so doubles stay exact)
func modpow(b, e, m):
    let r = 1
    while e > 0:
        if e % 2 == 1:
            r = r * b % m
        b = b * b % m
        e = e // 2
    return r
func run():
    let s = 0
    for i in range(1, 1500000):
        s = (s + modpow(i, 65537, 1000003)) % 1000003
    print(s)
run()
