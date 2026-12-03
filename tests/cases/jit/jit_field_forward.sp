# a field of an invariant instance updated every trip is carried in a register by the trace; memory must stay exact on every exit
class C:
    let n = 0
    let m = 0
    let f = 0.5
func run(c, k):
    for i in range(k):
        c.n += 1
        c.m += i
    return c.n + c.m
let c = C()
print(run(c, 100000), c.n, c.m)
# a second reference to the same object written in the loop (aliasing): no forwarding, same result
func alias(a, b, k):
    for i in range(k):
        a.n += 1
        b.n += 2
    return a.n
let d = C()
print(alias(d, d, 50000), d.n)
# float field
func fl(c, k):
    for i in range(k):
        c.f = c.f * 1.0000001 + 0.25
    return c.f
let e = C()
print(fl(e, 50000) > 12000, e.f > 12000)
# the loop leaves early: the fields hold the values of the last completed trips
func early(c, k):
    for i in range(k):
        c.n += 3
        if c.n > 150000:
            break
        c.m += 1
    return c.n
let g = C()
print(early(g, 100000), g.n, g.m)
# the field changes type in the middle of the loop: the trace leaves and the interpreter carries on
func retype(c, k):
    for i in range(k):
        if i == 30000:
            c.n = 1.5
        c.n += 1
    return c.n
let h = C()
print(retype(h, 60000), h.n)
# an error in a later trip leaves the earlier trips' stores in place
func boom(c, k):
    for i in range(k):
        c.n += 1
        c.m += 10 // (20000 - i)
    return c.n
let q = C()
try:
    boom(q, 40000)
catch err:
    print(err.kind, q.n, q.m)
# a method called in the loop that writes the field
class K:
    let t = 0
    func bump(self):
        self.t += 2
func viam(o, k):
    for i in range(k):
        o.bump()
        o.t += 1
    return o.t
let z = K()
print(viam(z, 70000), z.t)
