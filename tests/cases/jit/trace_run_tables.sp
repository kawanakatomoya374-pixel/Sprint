# tables whose integer keys follow each other (read through a guard on the whole table), loops unrolled inside a function, and
# constructors with literal defaults called from compiled code
func fill(first, n, f):
    let t = {}
    for i in range(n):
        t[first + i] = f(i)
    return t

func total(t, first, n, rounds):
    let s = 0
    for r in range(rounds):
        for i in range(n):
            s = (s + t[first + i] * (r % 7 + 1)) % 1000003
    return s

for first in [0, 1, 2, 5, 100, 101]:
    let t = fill(first, 16, (i) => i * 3 + 1)
    let u = fill(first, 16, (i) => i * 0.5)
    print(first, total(t, first, 16, 300), total(u, first, 16, 300))

# unrolled loops over small matrices, read and written table may be the same one
func mul(a, b, r):
    for i in range(4):
        for j in range(4):
            let s = 0.0
            for k in range(4):
                s += a[i * 4 + k] * b[k * 4 + j]
            r[i * 4 + j] = s
    return r

func ident(first):
    return fill(first, 16, (i) => 1.0 if i % 5 == 0 else 0.125)

func matrices(n):
    let a = ident(0)
    let b = ident(0)
    let r = fill(0, 16, (i) => 0.0)
    for i in range(n):
        mul(a, b, r)
        for q in range(16):
            r[q] = r[q] / (1.0 + r[q] * r[q]) + (q % 3) * 0.125
        if i % 50 == 49:
            mul(r, r, r)
            r[3] = r[3] + 0.25
            r[12] = r[12] - 0.125
            for q in range(16):
                r[q] = r[q] / (1.0 + r[q] * r[q])
        let x = a
        a = r
        r = x
    return a
let m = matrices(400)
print([m[i] for i in range(16)])

# the table changes its shape while the loop runs
func shapes(kind):
    let t = fill(0, 12, (i) => i + 1)
    let s = 0
    for i in range(2000):
        if i == 1500:
            if kind == 0:
                delete(t, 5)
            elif kind == 1:
                t["x"] = 1
            elif kind == 2:
                t[7] = 2.5
            elif kind == 3:
                for q in range(12, 200):
                    t[q] = q
            elif kind == 4:
                t[3] = nil
            elif kind == 5:
                for q in range(12):
                    delete(t, q)
                for q in range(11, -1, -1):
                    t[q] = q
        for k in range(12):
            s += (t[k] if k in t else 1000) ?? 7
    return s
for k in range(6):
    print(k, shapes(k))

# literals with more than eight consecutive keys
func lit(i, n):
    let t = {0: i, 1: n, 2: 2.5, 3: "s", 4: nil, 5: true, 6: i + 1, 7: 7, 8: 8, 9: n, 10: [i]}
    let u = {1: 1, 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7, 8: 8, 9: 9, 9: i, 10: 10}
    t[11] = i
    delete(u, 3)
    return [len(t), t[4], t[2], t[9], t[10][0], t[11], len(u), u[9], 3 in u]
let last = nil
for i in range(300):
    last = lit(i, i % 3)
print(last)
let order = []
for k in {5: 1, 6: 1, 7: 1, 8: 1, 9: 1, 10: 1, 11: 1, 12: 1, 13: 1, 4: 1}:
    order.append(k)
print(order)

# constructors that leave arguments to their defaults
class Node:
    let kind
    let a
    let b
    let c = 3
    func init(self, kind, a = nil, b = 2, c = "z"):
        self.kind = kind
        self.a = a
        self.b = b
        if c != nil:
            self.c = c
func build(i):
    if i % 4 == 0:
        return Node("n")
    if i % 4 == 1:
        return Node("a", i)
    if i % 4 == 2:
        return Node("b", Node("x", "y"), i * 0.5)
    return Node("c", [i], nil, nil)
func show(n):
    let a = n.a
    let b = a.kind if n.kind == "b" else a
    return f"{n.kind} {b} {n.b} {n.c}"
let ns = [build(i) for i in range(400)]
for i in range(396, 400):
    print(show(ns[i]))
