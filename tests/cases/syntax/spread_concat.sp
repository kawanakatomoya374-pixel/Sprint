func part0():
    let a = [1, 2]
    let b = [3]
    print([0, ...a, 9, ...b], [...a], [...a, ...b], a + b, a)
    let t = {x: 1, y: 2}
    print({...t, y: 5, z: 7}, {a: 0, ...t}, {...t})
    func f(p, q, r):
        return p + q + r
    print(f(...[1, 2, 3]))

part0()

print("ab" * 3, 2 * "x", "q" * 0, [1, 2] + [3], {a: 1} + {b: 2})
