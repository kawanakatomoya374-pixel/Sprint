# copy, merge and compare small tables
import table
func run():
    let base = {a: 1, b: 2, c: 3, d: 4, e: 5}
    let s = 0
    for i in range(200000):
        let t = table.copy(base)
        t.b = i
        table.merge(t, {f: i % 5, c: 9})
        s += t.b % 7 + t.f + t.c + len(t)
    print(s)
run()
