# a comparison used as a value whose left side was already computed, in functions called often enough to be compiled whole
func mk(n):
    let t = {}
    for i in range(1, n + 1):
        t[i] = i % 3 == 0
    return t
func rem(a, b):
    let u = {}
    u[a] = (a % b) < 2
    u[a + 1] = type(a % b) == "int"
    return u
func arr(xs, k):
    for i in range(len(xs)):
        xs[i] = (i % k) != 1
    return xs
let bad = 0
for k in range(600):
    let q = mk(k % 25)
    if len(q) != k % 25 or (k % 25 > 2 and (q[3] != true or q[1] != false)):
        bad = bad + 1
print(bad, mk(7))
for k in range(600):
    let q = rem(k, 5)
    if q[k] != (k % 5 < 2) or not q[k + 1]:
        bad = bad + 1
print(bad, rem(7, 4))
for k in range(600):
    let q = arr([0, 1.5, "x", nil], 3)
    if q[1] or not q[2]:
        bad = bad + 1
print(bad, arr([1, 2, 3, 4], 2))
