# an object in a loop variable that is also known by another name: the loop must keep working on that very object
class C:
    let b = 0
    let k = 0
    func init(self, b):
        self.b = b
    func inc(self):
        self.b = self.b + 1
        return self
func returned_self(n):          # the variable ends every turn holding the object it started with
    let x = C(0)
    let z = C(0)
    let q = C(0)
    for i in range(n):
        if i % 6 == 0:
            x = z
        elif i % 6 == 3:
            x = q
        x = x.inc()
    return [x.b, z.b, q.b, x == q, x == z]
func written_then_replaced(n):  # the first turn of every inner loop writes to an object that `keep` still names
    let s = 0
    for r in range(n):
        let keep = C(r)
        let x = keep
        for i in range(12):
            x.b = x.b + 5
            x = C(x.b + i)
        s = s * 3 % 1000003 + keep.b * 1000 + x.b
    return s
func not_run(n):                # an inner loop that ends at once: the object stays the same one
    let s = 0
    for r in range(n):
        let keep = C(r)
        let x = keep
        for i in range(r % 3 * 20):
            x = C(x.b + i)
        if x == keep:
            s += 1
        x.b += 1000
        s += keep.b
    return s
func both(n):                   # two variables given the same new object
    let x = C(0)
    let y = C(0)
    for i in range(n):
        x = C(x.b + 1)
        y = x
    y.b += 7
    return [x.b, y.b, x == y]
func swap(n):
    let x = C(1)
    let y = C(2)
    let x0 = x
    for i in range(n):
        let t = x
        x = y
        y = t
        x.k = x.k + 1
    return [x == x0, x.k, y.k]
func left_early(n):             # the loop is left after the replacement
    let s = 0
    for r in range(n):
        let x = C(r)
        let keep = x
        for i in range(100):
            x = C(x.b + 1)
            if x.b > r + r % 7 + 20:
                break
        x.b += 1
        s = (s * 7 + keep.b + x.b) % 1000003
    return s
print(returned_self(865))
print(written_then_replaced(500))
print(not_run(900))
print(both(3000))
print(swap(3001))
print(left_early(700))
