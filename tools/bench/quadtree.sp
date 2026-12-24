# point quadtree: insert and range query, class instances
class Quad:
    let x = 0.0
    let y = 0.0
    let w = 0.0
    let pts = []
    let kids = nil
    func init(self, x, y, w):
        self.x = x
        self.y = y
        self.w = w
        self.pts = []
    func insert(self, px, py):
        if self.kids != nil:
            let k = (1 if px >= self.x + self.w / 2 else 0) + (2 if py >= self.y + self.w / 2 else 0)
            self.kids[k].insert(px, py)
            return
        self.pts.append([px, py])
        if len(self.pts) > 8 and self.w > 1.0:
            let h = self.w / 2
            self.kids = [Quad(self.x, self.y, h), Quad(self.x + h, self.y, h), Quad(self.x, self.y + h, h), Quad(self.x + h, self.y + h, h)]
            let old = self.pts
            self.pts = []
            for p in old:
                self.insert(p[0], p[1])
    func count(self, x0, y0, x1, y1):
        if x1 < self.x or y1 < self.y or x0 >= self.x + self.w or y0 >= self.y + self.w:
            return 0
        let n = 0
        for p in self.pts:
            if p[0] >= x0 and p[0] <= x1 and p[1] >= y0 and p[1] <= y1:
                n += 1
        if self.kids != nil:
            for k in self.kids:
                n += k.count(x0, y0, x1, y1)
        return n
func run():
    let s = 0
    for r in range(8):
        let q = Quad(0.0, 0.0, 1024.0)
        for i in range(4000):
            q.insert((i * 7919 + r) % 1021 * 1.0, (i * 6007) % 1019 * 1.0)
        for i in range(1500):
            let x = (i * 31) % 900 * 1.0
            let y = (i * 57) % 900 * 1.0
            s += q.count(x, y, x + 100.0, y + 100.0)
    print(s)
run()
