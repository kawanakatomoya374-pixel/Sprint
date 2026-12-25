# the slot of a loop over a table is guessed to hold a table when all that is known is its type: indexing it by a number must not look behind it
func rows():
    return {1: [1, 2], 2: [3, 4]}
func at(p, t):
    for k, d in t:
        if p[0] >= d[0] and p[1] < d[1] + k:
            return [p[0] - d[0], k]
    return [p[0], 0]
func swap(t):
    for d in t:
        let s = t
    let q = t
    return q[1]
for i in range(30):
    if i % 10 == 0:
        print(at([i, 1], rows()), swap({1: "a"}))
