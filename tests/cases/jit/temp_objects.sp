# objects that live for one iteration only, made and read by inlined methods; some escape, some iterations leave early
class R:
    let x = 0
    let y = 0
    let w = 1
    func init(self, x, y, w):
        self.x = x
        self.y = y
        self.w = w
    func moved(self, dx, dy):
        return R(self.x + dx, self.y + dy, self.w)
    func hits(self, o):
        return self.x < o.x + o.w and o.x < self.x + self.w and self.y < o.y + o.w and o.y < self.y + self.w
func walk(n):
    let walls = [R(i * 13 % 50 + 8, i * 29 % 50 + 8, 3) for i in range(12)]
    let me = R(0, 0, 4)
    let hits = 0
    let kept = []
    for i in range(n):
        let m = me.moved((i * 7) % 5 - 2, (i * 11) % 5 - 1)
        let ok = true
        for w in walls:
            if m.hits(w):
                ok = false
                hits += 1
                break
        if ok:
            me = m
        if i % 500 == 0:
            kept.append(m)
        if me.x > 50 or me.y > 50 or me.x < 0 or me.y < 0:
            me = R((i * 3) % 50, (i * 5) % 50, 4)
    return [hits, me.x, me.y, [k.x + k.y for k in kept]]
func flags(n):
    let seen = false
    let c = 0
    let b = [false, true, false, false, true]
    for i in range(n):
        let f = b[i % 5]
        if f:
            c += 1
        if not f and seen:
            c += 2
        seen = i % 3 == 0
        let g = seen and f
        if g:
            c += 5
    return c
print(walk(4000), flags(4000))
