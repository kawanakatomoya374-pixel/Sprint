# k-means clustering of 2-D float points
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let seed = 23
    let xs = []
    let ys = []
    for i in range(20000):
        seed = (seed * 16807) % 2147483647
        xs.append((seed % 100000) / 1000.0)
        seed = (seed * 16807) % 2147483647
        ys.append((seed % 100000) / 1000.0)
    let k = 8
    let cx = []
    let cy = []
    for i in range(k):
        cx.append(xs[i])
        cy.append(ys[i])
    for it in range(100):
        let sx = fill(k, 0.0)
        let sy = fill(k, 0.0)
        let n = fill(k, 0)
        for i in range(len(xs)):
            let x = xs[i]
            let y = ys[i]
            let best = 0
            let bd = 1000000000.0
            for j in range(k):
                let dx = x - cx[j]
                let dy = y - cy[j]
                let d = dx * dx + dy * dy
                if d < bd:
                    bd = d
                    best = j
            sx[best] += x
            sy[best] += y
            n[best] += 1
        for j in range(k):
            if n[j] > 0:
                cx[j] = sx[j] / n[j]
                cy[j] = sy[j] / n[j]
    let tx = 0.0
    let ty = 0.0
    for j in range(k):
        tx += cx[j]
        ty += cy[j]
    print(tx, ty)
run()
