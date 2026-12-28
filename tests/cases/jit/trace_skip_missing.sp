# `let v = t[k]; if v != nil:` as the whole rest of a loop body: a missing entry skips to the next turn inside the trace
func move(pos, vel, dt):
    for id, p in pos:
        let v = vel[id]
        if v != nil:
            p.x += v.x * dt

func total(pos):
    let s = 0.0
    for id, p in pos:
        s += p.x * (id + 1)
    return s

# a sum made in the block is loop-carried: this shape is not skipped, and must still be right
func counted(keys, t):
    let s = 0
    let n = 0
    for i, k in keys:
        n += 1
        let v = t[k]
        if v != nil:
            s += v.x
    return [s, n]

func whiled(t, out, n):
    let i = 0
    while i < n:
        i += 1
        let v = t[i]
        if v != nil:
            out[i].x = out[i].x + v.x

# assigned in the block: a sum and a counter keep what they had on the turns without an entry
func summed(pos, vel):
    let s = 0.0
    let c = 0
    for id, p in pos:
        let v = vel[id]
        if v != nil:
            s += p.x * v.x
            c += 1
    return [s, c]

# assigned in the block, from a value made before the read
func last_of(pos, vel, x):
    let last = -1
    let seen = 0.0
    for id, p in pos:
        let v = vel[id]
        if v != nil:
            p.x += v.x
            last = id
            seen = x
    return [last, seen]

# assigned before the block and in it
func both(pos, vel):
    let m = 0
    for id, p in pos:
        m = id
        let v = vel[id]
        if v != nil:
            m = 0 - id
    return m

func make(n, keep):
    let pos = {}
    let vel = {}
    for i in range(n):
        pos[i] = {x: i * 1.0}
        if keep(i):
            vel[i] = {x: (i % 7) * 1.0}
    return [pos, vel]

func third(i):
    return i % 3 != 0
func rare(i):
    return i % 50 == 7
func not_last(i):
    return i < 290
func not_first(i):
    return i > 10

func run():
    for keep in [third, rare, not_last, not_first]:
        let w = make(300, keep)
        for f in range(300):
            move(w[0], w[1], 0.5)
        print(total(w[0]))
    # entries removed and put back while the trace is in use
    let w = make(300, third)
    for f in range(300):
        w[1][f] = nil
        w[1][299 - f] = {x: 2.0}
        move(w[0], w[1], 0.25)
    print(total(w[0]))
    let keys = []
    let t = {}
    for i in range(500):
        keys.append(i * 3)
        if i % 4 != 1:
            t[i * 3] = {x: i}
    let last = nil
    for f in range(200):
        last = counted(keys, t)
    print(last)
    let a = {}
    let out = {}
    for i in range(1, 401):
        out[i] = {x: 0}
        if i % 5 != 0:
            a[i] = {x: i}
    for f in range(200):
        whiled(a, out, 400)
    let s = 0
    for i in range(1, 401):
        s += out[i].x
    print(s)
    # a value of another type under a key, after the trace is made
    let m = make(300, third)
    for f in range(100):
        move(m[0], m[1], 0.5)
    m[1][5] = "not a table"
    try:
        move(m[0], m[1], 0.5)
    catch err:
        print("error")
    print(total(m[0]))

run()

func run2():
    for keep in [third, rare, not_last, not_first]:
        let w = make(300, keep)
        let a = nil
        let b = nil
        let c = nil
        for f in range(200):
            a = summed(w[0], w[1])
            b = last_of(w[0], w[1], f * 0.5)
            c = both(w[0], w[1])
        print(a)
        print(b)
        print(c)

run2()
