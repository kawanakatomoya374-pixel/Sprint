func gcd(a, b):
    while b != 0:
        let t = a % b
        a = b
        b = t
    return a
func popc(x):
    let c = 0
    while x != 0:
        c += x & 1
        x = x >> 1
    return c
func isq(n):
    let r = 0
    while (r + 1) * (r + 1) <= n:
        r += 1
    return r
func fm(a, b):
    let i = 0
    let s = 0
    while i < 20:
        s += (a - i * 7) % b + (a - i * 5) // b
        i += 1
    return s
func pw(a):
    let i = 0
    let s = 0
    while i < 30:
        s += ((i - 15) * a) // 8 + ((i - 15) * a) % 16 + (~i) + (-i) + (i << 3)
        i += 1
    return s
func ov(a):
    let i = 0
    let s = a
    while i < 100:
        s = s * 3
        i += 1
    return s
func early(n):
    let i = 0
    while true:
        if i * i > n:
            return i
        i += 1
    return 0
func isbig(n):
    let i = 0
    while i < n:
        i += 1
    return i > 500
let t = 0
let nb = 0
for k in range(1, 400):
    t += gcd(k * 12, 180) + popc(k * 977) + isq(k * 31) + fm(k, 7) + fm(-k, 5) + pw(k) + early(k)
for k in range(1, 800):
    if isbig(k):
        nb += 1
print(t, nb)

print(fm(100, -3), fm(-100, -3), fm(5, 0 + 1))
