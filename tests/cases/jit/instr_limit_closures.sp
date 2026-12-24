# a loop entered with a new closure every time: a trace that leaves at an entry check must not lose count of the instruction limit
func ap(t, f):
    let r = 0
    for x in t:
        r += f(x)
    return r
let d = [i for i in range(100)]
let s = 0
for r in range(1000000000):
    s += ap(d, x => x + r) % 7
