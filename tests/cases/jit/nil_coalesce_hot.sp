func f(n):
    let ts = [{"a": 1}, {"b": 2}, {"a": 3, "c": 4}, {}]
    let s = 0
    for i in range(n):
        let o = ts[i % 4]
        s += (o.a ?? 10) + (o.b ?? 20) + (o.c ?? o.a ?? 30)
        if o.a:
            s += 1
        if not o.b:
            s += 2
        if o.c != nil and o.c > 3:
            o.c += 1
            s += o.c
    return s
func g(n):
    let names = ["ab", "cd", "ef", "ab", "zz"]
    let s = 0
    let last = ""
    for i in range(n):
        let w = names[i % 5]
        if w == "ab":
            s += 1
        elif w == "cd":
            s += 10
        elif w < "f":
            s += 100
        if w == last:
            s += 1000
        last = w
    return [s, last]
func h(n):
    let s = 0
    for i in range(n):
        match i % 100:
            case 0:
                s += 1
            case 1 | 2:
                s += 2
            case 3..9:
                s += 3
            case 10..40:
                s += 4
            case _:
                s += 5
        let x = to_float(i % 7)
        match x:
            case 0.5..2.0:
                s += 7
            case 3.0..5.0:
                s += 9
            case _:
                s += 11
    return s
func k(n):
    let t = {x: 0, y: 1.5, on: false}
    for i in range(n):
        t.x += i
        t.y = t.y * 0.5 + 1.0
        t.on = i % 2 == 0
    return [t.x, t.y, t.on]
func m(n):
    let p = nil
    let c = 0
    for i in range(n):
        let q = nil
        if i % 3 == 0:
            q = i
        if q != nil:
            c += q
        if p == nil:
            c += 1
    return c
print(f(5000), g(5000), h(5000), k(500), m(3000))
