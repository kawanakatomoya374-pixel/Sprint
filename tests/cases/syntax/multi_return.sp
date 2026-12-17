func mm(xs):
    return xs[0], xs[1]
let a, b = mm([3, 4])
print(a, b)
let [c, d] = mm([5, 6])
print(c, d)
let p = 0
let q = 0
p, q = mm([7, 8])
print(p, q)
print(mm([1, 2]))
let x, ...rest = [1, 2, 3]
print(x, rest)
const k, m = [9, 10]
print(k, m)
