let {a, b: bb, ...rest} = {a: 1, b: 2, c: 3, d: 4}
print(a, bb, rest["c"], rest["d"], has(rest, "a"), has(rest, "b"), len(rest))
let {x = 9, ...others} = {y: 1}
print(x, others["y"], len(others))
let {p, ...none} = {p: 5}
print(p, len(none))
for {id, ...meta} in [{id: 1, tag: "u"}, {id: 2, tag: "v"}]:
    print(id, meta["tag"])
let {n: [h, ...t], ...r2} = {n: [1, 2, 3], z: 0}
print(h, t, r2["z"], len(r2))
