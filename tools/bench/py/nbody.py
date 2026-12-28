import math
def run(steps):
    x, y, vx, vy, dt = 0.0, 1.0, 0.5, 0.0, 0.001
    for i in range(steps):
        r2 = x * x + y * y
        r3 = r2 * math.sqrt(r2)
        vx -= x / r3 * dt
        vy -= y / r3 * dt
        x += vx * dt
        y += vy * dt
    return x + y
print(run(10000000))
