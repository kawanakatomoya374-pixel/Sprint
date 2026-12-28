class V:
    __slots__ = ("x", "y")
    def __init__(self, x, y):
        self.x = x
        self.y = y
def move(pos, vel, dt):
    for i, p in pos.items():
        v = vel.get(i)
        if v is not None:
            p.x += v.x * dt
            p.y += v.y * dt
def bounce(pos, vel):
    for i, p in pos.items():
        v = vel.get(i)
        if v is not None:
            if p.x < 0.0 or p.x > 100.0:
                v.x = -v.x
            if p.y < 0.0 or p.y > 100.0:
                v.y = -v.y
def run():
    pos = {}
    vel = {}
    for i in range(500):
        pos[i] = V(i % 100 * 1.0, i % 77 * 1.0)
        if i % 3 != 0:
            vel[i] = V((i % 5 - 2) * 1.0, (i % 3 - 1) * 2.0)
    for t in range(6000):
        move(pos, vel, 0.5)
        bounce(pos, vel)
    s = 0.0
    for p in pos.values():
        s += p.x + p.y
    print(s)
run()
