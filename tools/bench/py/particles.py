class P:
    def __init__(self, x, y, vx, vy):
        self.x = x
        self.y = y
        self.vx = vx
        self.vy = vy
    def step(self, dt):
        self.x += self.vx * dt
        self.y += self.vy * dt
        if self.x < 0.0 or self.x > 100.0:
            self.vx = 0.0 - self.vx
        if self.y < 0.0 or self.y > 100.0:
            self.vy = 0.0 - self.vy
def main():
    ps = []
    seed = 41
    for i in range(5000):
        seed = (seed * 16807) % 2147483647
        a = (seed % 1000) / 10.0
        seed = (seed * 16807) % 2147483647
        b = (seed % 1000) / 10.0
        ps.append(P(a, b, (seed % 7) - 3.0, (seed % 5) - 2.0))
    for r in range(600):
        for p in ps:
            p.step(0.1)
    sx = 0.0
    sy = 0.0
    for p in ps:
        sx += p.x
        sy += p.y
    print(int(sx * 100), int(sy * 100))
main()
