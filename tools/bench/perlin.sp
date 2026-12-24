# gradient noise
from math import floor
func fade(t):
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)
func lerp(t, a, b):
    return a + t * (b - a)
func grad(h, x, y):
    let u = x if h & 1 == 0 else -x
    let v = y if h & 2 == 0 else -y
    return u + v
func noise(p, x, y):
    let fx = floor(x)
    let fy = floor(y)
    let xi = fx & 255
    let yi = fy & 255
    let xf = x - fx
    let yf = y - fy
    let u = fade(xf)
    let v = fade(yf)
    let a = p[xi] + yi
    let b = p[xi + 1] + yi
    return lerp(v, lerp(u, grad(p[a], xf, yf), grad(p[b], xf - 1.0, yf)), lerp(u, grad(p[a + 1], xf, yf - 1.0), grad(p[b + 1], xf - 1.0, yf - 1.0)))
func run():
    let p = [(i * 167 + 13) % 256 for i in range(512)]
    let s = 0.0
    for r in range(50):
        for y in range(200):
            for x in range(200):
                s += noise(p, x * 0.07 + r, y * 0.07)
    print(s)
run()
