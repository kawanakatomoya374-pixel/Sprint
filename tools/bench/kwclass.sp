# many small temporary objects passed between functions
class Rect:
    let x = 0
    let y = 0
    let w = 0
    let h = 0
    func init(self, x, y, w, h):
        self.x = x
        self.y = y
        self.w = w
        self.h = h
    func moved(self, dx, dy):
        return Rect(self.x + dx, self.y + dy, self.w, self.h)
    func hits(self, o):
        return self.x < o.x + o.w and o.x < self.x + self.w and self.y < o.y + o.h and o.y < self.y + self.h
func run():
    let walls = [Rect(i * 13 % 100, i * 29 % 100, 5, 7) for i in range(30)]
    let me = Rect(0, 0, 4, 4)
    let hits = 0
    for i in range(2000000):
        let n = me.moved((i * 7) % 5 - 2, (i * 11) % 5 - 1)
        let ok = true
        for w in walls:
            if n.hits(w):
                ok = false
                hits += 1
                break
        if ok:
            me = n
        if me.x > 100 or me.y > 100 or me.x < 0 or me.y < 0:
            me = Rect((i * 3) % 100, (i * 5) % 100, 4, 4)
    print(hits, me.x, me.y)
run()
