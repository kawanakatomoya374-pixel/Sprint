import math
let W = 640
let H = 480
func blur(src, dst, k):
    for y in range(2, H - 2):
        for x in range(2, W - 2):
            let s = 0.0
            for dy in range(5):
                for dx in range(5):
                    s += k[dy * 5 + dx] * src[(y + dy - 2) * W + x + dx - 2]
            dst[y * W + x] = s
let src = []
let dst = []
for i in range(W * H):
    src.append((i * 31 % 255) * 1.0)
    dst.append(0.0)
let k = []
let tot = 0.0
for dy in range(5):
    for dx in range(5):
        let v = 1.0 / (1 + (dy - 2) * (dy - 2) + (dx - 2) * (dx - 2))
        k.append(v)
        tot += v
for i in range(25):
    k[i] = k[i] / tot
for r in range(2):
    blur(src, dst, k)
let t = 0.0
for i in range(W * H):
    t += dst[i]
print(math.floor(t))
