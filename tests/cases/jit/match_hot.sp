# patterns of match in hot code: arrays, tables, instances, nested, guards, shapes that change
class Pt:
    let x = 0
    let y = 0
    func init(self, x, y):
        self.x = x
        self.y = y
class Named:
    let name = "n"
func f(s):
    match s:
        case {kind: "circle", r: r}:
            return 3 * r * r
        case {kind: "rect", w: w, h: h}:
            return w * h
        case {x: x, y: y}:
            return x - y
        case {name: n}:
            return 77
        case [a, b]:
            return a * b
        case [a, [b, c], d]:
            return a + b * c + d
        case [a, b, c]:
            return a + b + c
        case []:
            return -1
        case 7:
            return 70
        case "s":
            return 5
        case nil:
            return -9
        case _:
            return 0
func one(items):
    let s = 0
    for it in items:
        match it:
            case [k, v]:
                s += k * v
            case {v: v}:
                s += v
            case _:
                s += 1
    return s
func run():
    let shapes = [{kind: "circle", r: 3}, {kind: "rect", w: 4, h: 5}, [2, 3], [1, 2, 3], 7, Pt(9, 4), Named(), [1, [2, 3], 4], [], "s", nil, true, 2.5, {}, {kind: "rect"}, {x: 1, y: nil}, {kind: "circle", r: 1, extra: 2}]
    let s = 0
    for i in range(4000):
        s += f(shapes[i % len(shapes)])
    print(s)
    let same = [[i, 2] for i in range(200)]
    for r in range(20):
        s += one(same)
    print(s)
    let grow = [1]
    for i in range(300):
        s += one([[i, 1], {v: i}, grow])
        grow.append(i)
        if len(grow) > 4:
            grow = []
    print(s)
    let t = {v: 1}
    for i in range(400):
        s += one([t])
        if i % 3 == 0:
            t.v = nil
        else:
            t.v = i
        if i == 200:
            for k in range(30):
                t["k{k}"] = k
    print(s)
run()
