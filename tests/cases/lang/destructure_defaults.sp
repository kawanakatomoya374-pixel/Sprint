let [a, b = 5, [c, d = 7]] = [1, 2, [3]]
print(a, b, c, d)
let [p, q = 10] = [1]
print(p, q)
let {x, y = 2, z: {w = 4}} = {x: 1, z: {}}
print(x, y, w)
for [k, v = "dflt"] in [[1], [2, "z"]]:
    print(k, v)
