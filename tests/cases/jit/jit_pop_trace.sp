func walk(n):
    let st = []
    let seed = 1
    let s = 0
    for i in range(n):
        seed = (seed * 75 + 74) % 65537
        if seed % 3 != 0:
            st.append(seed)
        elif len(st) > 0:
            s += st.pop()
    return [s, len(st)]

func drain(n):
    let st = []
    for i in range(n):
        st.append(i * 0.5)
    let t = 0.0
    while len(st) > 0:
        t += st.pop()
    return t

let r = walk(200000)
print(r[0], r[1])
let r2 = walk(5)
print(r2[0], r2[1])
print(drain(3000))
let e = []
let caught = 0
for i in range(50):
    if len(e) > 0:
        e.pop()
    else:
        caught += 1
        e.append(i)
print(caught, len(e))
