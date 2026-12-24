# traces and regions over runs: int, float and string values, holes, appends inside loops
func sum(t, a, b):
    let s = 0
    for i in range(a, b):
        s = s + t[i]
    return s
func fill(n, base):
    let t = {}
    for i in range(n):
        t[base + i] = i * 3
    return t
for r in range(3):
    let t = fill(1000, r * 100 - 50)
    print(len(t), sum(t, r * 100 - 50, r * 100 + 950))
    for i in range(r * 100, r * 100 + 200):
        t[i] = t[i] + 1
    print(sum(t, r * 100 - 50, r * 100 + 950))
    t[r * 100 + 7] = nil
    print(t[r * 100 + 7], t[r * 100 + 8], len(t), sum(t, r * 100 + 8, r * 100 + 950))
    t[r * 100 + 7] = 1.5
    print(sum(t, r * 100 - 50, r * 100 + 950))
    t["name"] = "x"
    print(t["name"], len(t))
func pushpop(n):
    let t = {}
    let top = 0
    let s = 0
    for i in range(n):
        top = top + 1
        t[top] = i
        if i % 3 == 2:
            s = s + t[top] + t[top - 1]
            t[top] = nil
            top = top - 1
    return [s, top, len(t)]
print(pushpop(5000))
func queue(n):
    let t = {}
    let first = 0
    let last = 0
    let s = 0
    for i in range(n):
        t[last] = i
        last = last + 1
        if i % 2 == 1:
            s = s + t[first]
            t[first] = nil
            first = first + 1
    return [s, first, last, len(t)]
print(queue(5000))
