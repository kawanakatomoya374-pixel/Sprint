# closures and captured locals in compiled loops
func mk(n):
    let acc = 0
    for i in range(n):
        let f = func(): i * 2
        acc += f()
    return acc
print(mk(5000))

func ring(n):
    let r = []
    for k in range(8):
        r.append(0)
    let acc = 0
    for i in range(n):
        r[i % 8] = func(): i
        acc += r[(i + 3) % 8]() if i >= 8 else 0
    return acc
print(ring(5000))

func counter(n):
    let total = 0
    for i in range(n):
        let c = 0
        func inc():
            c += 1
            return c
        inc()
        inc()
        total += inc() + c
    return total
print(counter(3000))

func nested(n):
    let acc = 0
    let base = 10
    for i in range(n):
        func outer(x):
            func inner(y):
                return x + y + base + i
            return inner(1)
        acc += outer(i)
    return acc
print(nested(2000))

func shared(n):
    let acc = 0
    for i in range(n):
        let v = i
        func get():
            return v
        func set(x):
            v = x
        set(v + 1)
        acc += get() + v
    return acc
print(shared(3000))

func many(n):
    let a = 1
    let b = 2
    let c = 3
    let d = 4
    let acc = 0
    for i in range(n):
        let f = func(): a + b + c + d + i
        acc += f()
        a += 1
    return acc
print(many(3000))

func gcchurn(n):
    let keep = []
    let acc = 0
    for i in range(n):
        let f = func(): i
        if i % 100 == 0:
            keep.append(f)
        acc += f()
    let s = 0
    for g in keep:
        s += g()
    return [acc, s, len(keep)]
print(gcchurn(50000))

func with_try(n):
    let acc = 0
    for i in range(n):
        try:
            let f = func(): 100 // (i % 3)
            acc += f()
        catch e:
            acc += 1
    return acc
print(with_try(3000))
