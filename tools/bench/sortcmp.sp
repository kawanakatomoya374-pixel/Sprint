let seed = 9
let a = []
for i in range(120000):
    seed = (seed * 75 + 74) % 65537
    a.append([seed, i])
a.sort(func(x, y): x[0] < y[0] or (x[0] == y[0] and x[1] < y[1]))
let s = 0
for i in range(0, len(a), 1000):
    s += a[i][0] * 7 + a[i][1]
print(s)
