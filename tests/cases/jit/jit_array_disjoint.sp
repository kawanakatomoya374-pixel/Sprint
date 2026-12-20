# reads of one constant slot after writes to other constant slots of the same array stay in the trace; a read of a written slot must still see the write
let c = [0, 0, 0, 0]
for r in range(5000):
    c[0] += 3
    c[1] += 2
    c[2] += c[0] - c[1]
    c[3] += c[2] % 5
print(c[0], c[1], c[2], c[3])
let a = [1, 2, 3]
let b = a
let s = 0
for r in range(5000):
    a[0] = r
    s += b[0] + a[1]
    a[1] = s % 7
print(s, a[0], a[1])
let f = [1.5, 2.5, 0.0]
for r in range(5000):
    f[0] += 0.5
    f[2] += f[1] * f[0]
print(f[0], f[2])
func g(n, k):
    k[0] += n
    k[1] += 2
    return n
let k = [0, 0]
let t = 0
for r in range(5000):
    t += g(r % 3, k)
print(k[0], k[1], t)
let w = [0, 0, 0]
let u = 0
for r in range(5000):
    w[0] += 1
    w[0] += 2
    w[1] = w[0] * 2
    u += w[1] - w[0]
    w[2] = u
print(w[0], w[1], w[2], u)
let w2 = [0.0, 1.0]
for r in range(5000):
    w2[0] = w2[0] + 0.5
    w2[0] = w2[0] * 1.0001
    w2[1] += w2[0]
print(w2[0], w2[1])
# indices / arrays that are different on every trace iteration but coincide later (the guard fails, the interpreter re-runs the iteration)
func bf(re, im, half, reps):
    for r in range(reps):
        for jj in range(half):
            let b = jj + half
            let xr = re[b] * 2.0 + im[b]
            re[b] = re[jj] - xr
            im[b] = im[jj] + xr
            re[jj] += xr
let n1 = 64
let ra = []
let rb = []
for i in range(2 * n1):
    ra.append(1.0 * (i % 5))
    rb.append(0.5 * (i % 3))
bf(ra, rb, n1, 30)
print(ra[0], ra[n1], rb[5], rb[n1 + 7])
let sa = [1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0]
bf(sa, sa, 4, 3)
print(sa[0], sa[1], sa[4], sa[7])
func shift(a, d, n):
    for i in range(n):
        a[i + d] = a[i] + 1
        a[i] += a[i + d] * 0
let sh = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
shift(sh, 3, 9)
shift(sh, 0, 9)
shift(sh, 1, 9)
print(sh[0], sh[3], sh[8], sh[9], sh[10])
