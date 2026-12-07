let a = [1, 2, 3]
a.extend(a)
print(a)
let b = [1.5, 2.5]
b.extend([3.5])
print(b)
let c = [1, 2]
c.extend([1.5])
print(c)
let d = [true, false]
d.extend([false, true, true])
print(d)
let e = []
e.extend([4, 5])
print(e)
let f = ["x"]
f.extend(["y", "z"])
print(f)
let g = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
g.extend(g)
g.extend(g)
print(len(g), g[39], g[19])
