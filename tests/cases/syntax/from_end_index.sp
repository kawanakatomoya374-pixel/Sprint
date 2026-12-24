let a = [10, 20, 30, 40]
print(a[^1], a[^4], a[^2])
a[^1] = 99
a[^2] += 1
print(a, a[^3:], a[:^1], a[^3:^1])
let s = "hello"
print(s[^1], s[^5], s[^3:])
let o = {xs: [1, 2, 3]}
print(o.xs[^1], o.xs[^2:])
func last(v):
    return v[^1]
print(last([7, 8]))
let m = [[1, 2], [3, 4]]
print(m[^1][^1], m[0][^2])
try:
    print(a[^5])
catch e:
    print(e.kind)
let n = 2
print(a[^n])
