# flocking: nested loops over instances with float fields
from math import sqrt
class Boid:
    let x = 0.0
    let y = 0.0
    let vx = 0.0
    let vy = 0.0
    func init(self, x, y, vx, vy):
        self.x = x
        self.y = y
        self.vx = vx
        self.vy = vy
func run():
    let bs = [Boid((i * 37) % 100 * 1.0, (i * 53) % 100 * 1.0, (i % 5 - 2) * 0.1, (i % 7 - 3) * 0.1) for i in range(80)]
    for t in range(1000):
        for b in bs:
            let cx = 0.0
            let cy = 0.0
            let n = 0
            for o in bs:
                if o != b:
                    let dx = o.x - b.x
                    let dy = o.y - b.y
                    if dx * dx + dy * dy < 400.0:
                        cx += dx
                        cy += dy
                        n += 1
            if n > 0:
                b.vx += cx / n * 0.001
                b.vy += cy / n * 0.001
            let sp = sqrt(b.vx * b.vx + b.vy * b.vy)
            if sp > 1.0:
                b.vx = b.vx / sp
                b.vy = b.vy / sp
        for b in bs:
            b.x = (b.x + b.vx) % 100.0
            b.y = (b.y + b.vy) % 100.0
    let s = 0.0
    for b in bs:
        s += b.x + b.y
    print(s)
run()
