# edge filter on an integer image with clamping
from math import abs
func run():
    let w = 160
    let h = 120
    let src = [(x * x + y * 3 + x * y) % 256 for y in range(h) for x in range(w)]
    let dst = [0 for i in range(w * h)]
    let s = 0
    for r in range(200):
        for y in range(1, h - 1):
            for x in range(1, w - 1):
                let i = y * w + x
                let gx = src[i - w + 1] + 2 * src[i + 1] + src[i + w + 1] - src[i - w - 1] - 2 * src[i - 1] - src[i + w - 1]
                let gy = src[i + w - 1] + 2 * src[i + w] + src[i + w + 1] - src[i - w - 1] - 2 * src[i - w] - src[i - w + 1]
                let v = abs(gx) + abs(gy)
                dst[i] = 255 if v > 255 else v
        s += dst[(r * 131) % (w * h)]
    print(s)
run()
