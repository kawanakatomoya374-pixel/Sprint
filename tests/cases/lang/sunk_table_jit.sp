func pt(x, y):
    return {"x": x, "y": y}

func basic():
    let acc = 0
    for i in range(0, 300000):
        let t = {"a": i, "b": 2}
        acc += t["a"] + t["b"] + len(t)
    return acc

func mixed():
    let acc = 0
    let f = 0.5
    for i in range(0, 300000):
        let t = {"f": f, "n": i * 2, "ok": i > 5}
        acc += t["n"]
        if t["ok"]:
            acc += 1
        f = t["f"] + 0.25
    return [acc, f]

func through_calls():
    let acc = 0
    for i in range(0, 300000):
        let p = pt(i, 3)
        acc += p["x"] * p["y"]
    return acc

# real tables keep working: string keys read from an existing table, a missing key, writes, a repeated key, a key built at run time
func real_tables():
    let acc = 0
    let base = {"k": 7, "m": 8}
    let miss = 0
    for i in range(0, 300000):
        acc += base["k"] + base["m"]
        let t = {"a": i, "a": 5}
        acc += t["a"]
        let u = {"p": i}
        u["q"] = 2
        acc += u["q"]
        let w = {"z": 1}
        if w["nope"] == nil:
            miss += 1
    return [acc, miss]

func escapes():
    let keep = []
    let acc = 0
    for i in range(0, 300000):
        let t = {"v": i}
        if i % 100000 == 0:
            keep.append(t)
        acc += t["v"]
    return [acc, keep]

func ovf():
    let big = 9223372036854000000
    let z = 0
    try:
        for i in range(0, 300000):
            let t = {"b": big, "i": i}
            big += 3000
            z = t["b"] + t["i"] - t["i"]
    catch e:
        return ["overflow", z, big]
    return [z, big]

print(basic())
print(mixed())
print(through_calls())
print(real_tables())
print(escapes())
print(ovf())
