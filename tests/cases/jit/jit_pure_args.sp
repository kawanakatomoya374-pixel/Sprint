# self-recursive integer functions whose call arguments are swapped, rotated, constants, and nested calls
func gcdr(a, b):
    if b == 0:
        return a
    return gcdr(b, a % b)
func swp(a, b, n):
    if n == 0:
        return a * 10 + b
    return swp(b, a, n - 1)
func rot(a, b, c, n):
    if n == 0:
        return a * 100 + b * 10 + c
    return rot(b, c, a, n - 1)
func mix(a, b, n):
    if n == 0:
        return a - b
    return mix(b + 1, n, n - 1) + mix(7, a, 0)
let s = 0
for i in range(300):
    s += swp(1, 2, i % 5) + rot(1, 2, 3, i % 7) + mix(i, 3, i % 6)
print(s)
print(swp(3, 4, 1), swp(3, 4, 2), rot(1, 2, 3, 1), rot(1, 2, 3, 2), mix(5, 9, 4))
