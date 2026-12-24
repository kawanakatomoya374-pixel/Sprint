# string-key lookups of small tables in compiled code: hits at other positions than at compile time, absent keys, keys that are not interned,
# deleted keys, integer keys between string keys, tables that grow an index, and stores right after a lookup
func pick(t, k):
    return t[k]
func run():
    let recs = [{a: 1, b: 2}, {b: 3, a: 4}, {b: 5}, {}, {x: 0, y: 0, z: 0, a: 6, b: 7}]
    let big = {}
    for i in range(20):
        big["k" .. i] = i
    big.a = 100
    recs.append(big)
    let s = 0
    let none = 0
    for r in range(300):
        for t in recs:
            s += t.a ?? 1000
            let v = t.b
            if v == nil:
                none += 1
            else:
                s += v
            s += t["zz"] ?? 0
    print(s, none)
    let long1 = "a key that is much too long to be interned by the string table, really " .. 1
    let long2 = "a key that is much too long to be interned by the string table, really " .. 1
    let m = {q: 1}
    m[long1] = 10
    let names = ["q", long2, "w", "q"]
    let hit = 0
    for i in range(400):
        let k = names[i % 4]
        if m[k] != nil:
            m[k] += 1
            hit += 1
    print(hit, m.q, m[long1], len(m), m.w)
    let mix = {}
    mix[1] = "one"
    mix.p = 0
    mix[2] = "two"
    mix.q = 0
    let ks = ["p", "q"]
    for i in range(500):
        let k = ks[i % 2]
        mix[k] = mix[k] + i
        if i == 250:
            mix[1] = nil
            mix.r = 1
    print(mix.p, mix.q, mix[1], mix[2], mix.r)
    let nest = {u: {n: 0}, v: {n: 0}}
    let who = ["u", "v", "u"]
    for i in range(300):
        nest[who[i % 3]].n += i
        nest[who[i % 3]]["n"] += 1
    print(nest.u.n, nest.v.n)
    let tot = 0
    for i in range(200):
        tot += pick({k: i}, "k") + (pick({j: i}, "k") ?? 1)
    print(tot)
run()
