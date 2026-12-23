# connected regions of a random grid, with an explicit stack
func run():
    let w = 2000
    let h = 2000
    let seed = 21
    let g = []
    for i in range(w * h):
        seed = (seed * 16807) % 2147483647
        g.append(if_wall(seed))
    let regions = 0
    let biggest = 0
    for s in range(w * h):
        if g[s] != 0:
            continue
        regions += 1
        let size = 0
        let st = [s]
        g[s] = 2
        while len(st) > 0:
            let p = st.pop()
            size += 1
            let x = p % w
            if x > 0 and g[p - 1] == 0:
                g[p - 1] = 2
                st.append(p - 1)
            if x < w - 1 and g[p + 1] == 0:
                g[p + 1] = 2
                st.append(p + 1)
            if p >= w and g[p - w] == 0:
                g[p - w] = 2
                st.append(p - w)
            if p < w * h - w and g[p + w] == 0:
                g[p + w] = 2
                st.append(p + w)
        if size > biggest:
            biggest = size
    print(regions, biggest)
func if_wall(s):
    if s % 100 < 40:
        return 1
    return 0
run()
