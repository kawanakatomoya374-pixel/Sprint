# integer helper functions with loops and locals, called from hot loops (native leaf functions)
func popcount(x):
    let c = 0
    while x != 0:
        x &= x - 1
        c += 1
    return c
func gcd(a, b):
    while b != 0:
        let t = a % b
        a = b
        b = t
    return a
func collatz(n):
    let steps = 0
    while n != 1:
        if n % 2 == 0:
            n = n // 2
        else:
            n = 3 * n + 1
        steps += 1
    return steps
func isqrt(n):
    let lo = 0
    let hi = n + 1
    while hi - lo > 1:
        let mid = (lo + hi) // 2
        if mid * mid <= n:
            lo = mid
        else:
            hi = mid
    return lo
func mixbits(x, k):
    let r = 0
    let i = 0
    while i < k:
        r = (r ^ (x << 3)) & 1048575
        x = (x >> 1) + i
        i += 1
    return r
func isperfect(n):
    let s = 0
    let d = 1
    while d < n:
        if n % d == 0:
            s += d
        d += 1
    return s == n
func negmod(a, b):
    let i = 0
    let r = 0
    while i < 3:
        r += a % b + a // b
        i += 1
    return r
let t = 0
for i in range(1, 4000):
    t += popcount(i * 977) + gcd(i * 6, 90) + collatz(i % 97 + 1) + isqrt(i * 31) + mixbits(i, 5)
    if isperfect(i % 500 + 1):
        t += 1
print(t)
let m = 0
for i in range(1, 600):
    m += negmod(-i * 7, 5) + negmod(i * 7, -5) + negmod(-i * 7, -5) + negmod(i, 3)
print(m)
let z = 0
for i in range(300):
    try:
        z += negmod(i, i - 150)
    catch e:
        z += 1000
print(z)

# constant divisors that are not powers of two, with negative dividends
func divk(n):
    let i = 0
    let r = 0
    while i < 2:
        r += n % 10 + n // 10 + n % 7 * 3 + n // 7 - n % 1000003 + n // 1000003
        i += 1
    return r
let q = 0
for i in range(-3000, 3000):
    q += divk(i) + divk(i * 100003) + divk(-i * 977)
print(q)
