# binary search tree with random priorities, table nodes, split/merge
let seed = 12345
func rnd():
    seed = (seed * 1103515 + 12345) % 1000003
    return seed
func merge(a, b):
    if a == nil:
        return b
    if b == nil:
        return a
    if a.pri > b.pri:
        a.r = merge(a.r, b)
        return a
    b.l = merge(a, b.l)
    return b
func split(t, key):
    if t == nil:
        return [nil, nil]
    if t.key < key:
        let [a, b] = split(t.r, key)
        t.r = a
        return [t, b]
    let [a, b] = split(t.l, key)
    t.l = b
    return [a, t]
func run():
    let root = nil
    let s = 0
    for i in range(30000):
        let k = (i * 7919) % 30011
        let [a, b] = split(root, k)
        root = merge(merge(a, {key: k, pri: rnd(), l: nil, r: nil}), b)
    let n = root
    while n != nil:
        s += n.key
        n = n.l
    n = root
    while n != nil:
        s += n.key
        n = n.r
    print(s)
run()
