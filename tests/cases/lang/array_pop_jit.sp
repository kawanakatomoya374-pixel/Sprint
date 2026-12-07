# array.pop() in compiled loops: packed and mixed arrays, an empty array raises, a changed receiver type still works
func drain(a, n):
    let acc = 0
    for i in range(n):
        a.append(i)
        acc += a.pop()
    return acc
print(drain([], 5000), drain([1, 2, 3], 5000))

func mixed(n):
    let a = ["x", 1, 2.5]
    let out = 0
    for i in range(n):
        a.append("s")
        let v = a.pop()
        if v == "s":
            out += 1
    return [out, len(a), a.pop(), a.pop(), a.pop()]
print(mixed(3000))

func empty(n):
    let a = [1]
    let acc = 0
    for i in range(n):
        acc += a.pop()
    return acc
try:
    print(empty(10))
catch e:
    print("error", e)

class Stack:
    let n = 0
    func pop(self):
        self.n += 1
        return self.n
func poly(xs, n):
    let acc = 0
    for i in range(n):
        let x = xs[i % 2]
        if i % 2 == 0:
            x.append(i)
        acc += x.pop()
    return acc
print(poly([[], Stack()], 4000))
try:
    print(poly([[1], [2]], 4000))
catch e:
    print("error", e)

# the other plain array methods in compiled loops
func methods(n):
    let b = []
    let acc = 0
    for i in range(n):
        b.insert(0, i)
        b.insert(len(b), i)
        let c = b.slice(0, 2)
        acc += len(c) + b.index_of(i) + (1 if b.contains(i) else 0)
        b.remove_at(0)
        b.reverse()
        if len(b) > 40:
            b.clear()
        let d = b.copy()
        d.extend([1, 2])
        acc += len(d) + b.capacity() * 0
    return [acc, len(b)]
print(methods(5000))
func bad(n, k):
    let b = [1, 2]
    for i in range(n):
        b.insert(k, i)
        b.pop()
    return len(b)
print(bad(100, 1))
try:
    print(bad(100, 9))
catch e:
    print("error", e)
func bad2(n):
    let b = [1, 2]
    for i in range(n):
        b.remove_at(5)
try:
    bad2(100)
catch e:
    print("error", e)
func bad3(n):
    let b = [1, 2]
    for i in range(n):
        b.extend(7)
try:
    bad3(100)
catch e:
    print("error", e)
