let a = [1, 2, 3, 4, 5]
let t = 0
func rd(i):
    return a[i] + a[0]
func sw(i, j):
    let x = a[i]
    a[i] = a[j]
    a[j] = x
    return 0
for r in range(3000):
    sw(r % 5, (r + 2) % 5)
    t += rd(r % 5)
print(t, a)

# the variable stops holding an array of the sampled kind while the code is hot
let m = [1.5, 2.5, 3.5]
let u = 0.0
func g(i):
    return m[i % 3]
for r in range(4000):
    if r == 2500:
        m = [7, 8, 9]
    if r == 3500:
        m = {0: 1, 1: 2, 2: 3}
    u += g(r)
print(u)

let n = [10, 20, 30]
func h(i):
    return n[i % 3]
let w = 0
for r in range(3000):
    if r == 2000:
        n = [1.5, 2.5, 3.5]
    w += h(r)
print(w)
