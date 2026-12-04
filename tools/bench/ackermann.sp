func ack(m, n):
    if m == 0:
        return n + 1
    if n == 0:
        return ack(m - 1, 1)
    return ack(m - 1, ack(m, n - 1))
let s = 0
for i in range(30):
    s += ack(2, 300) + ack(3, 5)
print(s)
