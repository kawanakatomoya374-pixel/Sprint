# ---- love.math --------------------------------------------------------------
export class RandomGenerator extends Base:
    let state = [0]
    let low = 0
    let high = 0
    let spare = nil
    func init(self, low = 0xCBBF7A44, high = 0x0139408D):
        self.setSeed(low, high)
    func setSeed(self, low, high = nil):
        if high == nil:
            let v = to_int(low)
            self.low = v & 0xffffffff
            self.high = v >> 32 & 0xffffffff
        else:
            self.low = to_int(low) & 0xffffffff
            self.high = to_int(high) & 0xffffffff
        self.state = [_love.seed(self.low, self.high)]
        self.spare = nil
    func getSeed(self):
        return [self.low, self.high]
    func getState(self):
        return to_string(self.state[0])
    func setState(self, s):
        let neg = s[0] == 45
        let v = 0
        for i in range(1 if neg else 0, len(s)):
            v = v * 10 - (s[i] - 48)
        self.state = [v if neg else -v]
    func random(self, a = nil, b = nil):
        let r = _love.rand(self.state)
        if a == nil:
            return r
        if b == nil:
            return mth.floor(r * a) + 1
        return mth.floor(r * (b - a + 1)) + a
    func randomNormal(self, dev = 1.0, mean = 0.0):
        let v = self.spare
        if v != nil:
            self.spare = nil
        else:
            let r = mth.sqrt(-2.0 * mth.log(1.0 - _love.rand(self.state)))
            let phi = 2.0 * mth.pi * (1.0 - _love.rand(self.state))
            self.spare = r * mth.cos(phi)
            v = r * mth.sin(phi)
        return v * (dev ?? 1.0) + (mean ?? 0.0)
    override func kinds(self):
        return ["RandomGenerator", "Object"]
let rng = RandomGenerator()

# x' = a x + c y + e, y' = b x + d y + f
export class Transform extends Base:
    let m = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
    func init(self, x = 0, y = 0, r = 0, sx = 1, sy = nil, ox = 0, oy = 0, kx = 0, ky = 0):
        self.m = placed([1.0, 0.0, 0.0, 1.0, 0.0, 0.0], x ?? 0, y ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0)
    func clone(self):
        let t = Transform()
        t.m = self.m.copy()
        return t
    func apply(self, o):
        self.m = product(self.m, o.m)
        return self
    func inverse(self):
        let t = Transform()
        t.m = inverted(self.m)
        return t
    func reset(self):
        self.m = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
        return self
    func setTransformation(self, x, y, r = 0, sx = 1, sy = nil, ox = 0, oy = 0, kx = 0, ky = 0):
        self.m = placed([1.0, 0.0, 0.0, 1.0, 0.0, 0.0], x, y, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0)
        return self
    func translate(self, x, y):
        self.m = product(self.m, [1.0, 0.0, 0.0, 1.0, x, y])
        return self
    func rotate(self, r):
        self.m = product(self.m, [mth.cos(r), mth.sin(r), -mth.sin(r), mth.cos(r), 0.0, 0.0])
        return self
    func scale(self, sx, sy = nil):
        self.m = product(self.m, [sx, 0.0, 0.0, sy ?? sx, 0.0, 0.0])
        return self
    func shear(self, kx, ky):
        self.m = product(self.m, [1.0, ky, kx, 1.0, 0.0, 0.0])
        return self
    func transformPoint(self, x, y):
        return through(self.m, x, y)
    func inverseTransformPoint(self, x, y):
        return through(inverted(self.m), x, y)
    func setMatrix(self, a, ...v):
        let columns = false
        if type(a) == "string":
            columns = one_of("matrix layout", a, ["row", "column"]) == "column"
        else:
            v.insert(0, a)
        if len(v) == 1:
            v = _love.list(v[0])
        if type(v[0]) == "array" or type(v[0]) == "table":
            v = flat([_love.list(r) for r in v])
        let m = [numf(x) for x in v]
        self.m = narrow(m if columns else turned(m))
        return self
    func isAffine2DTransform(self):
        return len(self.m) == 6
    func getMatrix(self):
        let m = self.m
        if len(m) != 6:
            return turned(m)
        return [m[0], m[2], 0.0, m[4], m[1], m[3], 0.0, m[5], 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]
    override func kinds(self):
        return ["Transform", "Object"]
# a matrix with a third dimension is kept as all 16 numbers, column by column
func wide(m):
    return m if len(m) == 16 else [m[0], m[1], 0.0, 0.0, m[2], m[3], 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, m[4], m[5], 0.0, 1.0]
func narrow(m):
    if mth.abs(m[2]) + mth.abs(m[3]) + mth.abs(m[6]) + mth.abs(m[7]) + mth.abs(m[8]) + mth.abs(m[9]) + mth.abs(m[11]) + mth.abs(m[14]) + mth.abs(m[10] - 1.0) + mth.abs(m[15] - 1.0) > 0.00001:
        return m
    return [m[0], m[1], m[4], m[5], m[12], m[13]]
func turned(m):
    return [m[i % 4 * 4 + i // 4] for i in range(16)]
func product(p, q):
    if len(p) != 6 or len(q) != 6:
        let a = wide(p)
        let b = wide(q)
        return narrow([a[i % 4] * b[i // 4 * 4] + a[4 + i % 4] * b[i // 4 * 4 + 1] + a[8 + i % 4] * b[i // 4 * 4 + 2] + a[12 + i % 4] * b[i // 4 * 4 + 3] for i in range(16)])
    return [p[0] * q[0] + p[2] * q[1], p[1] * q[0] + p[3] * q[1], p[0] * q[2] + p[2] * q[3], p[1] * q[2] + p[3] * q[3], p[0] * q[4] + p[2] * q[5] + p[4], p[1] * q[4] + p[3] * q[5] + p[5]]
func inverted(m):
    if len(m) != 6:
        return inverted4(m)
    let d = m[0] * m[3] - m[1] * m[2]
    if d == 0:
        return m
    return [m[3] / d, -m[1] / d, -m[2] / d, m[0] / d, (m[2] * m[5] - m[3] * m[4]) / d, (m[1] * m[4] - m[0] * m[5]) / d]
func inverted4(m):
    let a = [[m[c * 4 + r] for c in range(4)] + [1.0 if c == r else 0.0 for c in range(4)] for r in range(4)]
    for c in range(4):
        let best = c
        for r in range(c + 1, 4):
            if mth.abs(a[r][c]) > mth.abs(a[best][c]):
                best = r
        if a[best][c] == 0.0:
            return m
        let t = a[c]
        a[c] = a[best]
        a[best] = t
        let k = a[c][c]
        a[c] = [v / k for v in a[c]]
        for r in range(4):
            if r != c:
                let f = a[r][c]
                a[r] = [a[r][i] - a[c][i] * f for i in range(8)]
    return narrow([a[i % 4][4 + i // 4] for i in range(16)])
func through(m, x, y):
    if len(m) != 6:
        return [m[0] * x + m[4] * y + m[12], m[1] * x + m[5] * y + m[13]]
    return [m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]]
func placed(m, x, y, r, sx, sy, ox, oy, kx, ky):
    let c = mth.cos(r)
    let s = mth.sin(r)
    let a = [c * sx - ky * s * sy, s * sx + ky * c * sy, kx * c * sx - s * sy, kx * s * sx + c * sy, 0.0, 0.0]
    a[4] = x - ox * a[0] - oy * a[2]
    a[5] = y - ox * a[1] - oy * a[3]
    return product(m, a)

export class BezierCurve extends Base:
    let p = []
    func init(self, p):
        self.p = p
    func getControlPointCount(self):
        return len(self.p) // 2
    func getControlPoint(self, i):
        let k = i - 1 if i > 0 else len(self.p) // 2 + i
        return [self.p[k * 2], self.p[k * 2 + 1]]
    func setControlPoint(self, i, x, y):
        let k = i - 1 if i > 0 else len(self.p) // 2 + i
        self.p[k * 2] = x
        self.p[k * 2 + 1] = y
    func insertControlPoint(self, x, y, i = -1):
        let k = i - 1 if i > 0 else len(self.p) // 2 + i + 1
        self.p.insert(k * 2, x)
        self.p.insert(k * 2 + 1, y)
    func removeControlPoint(self, i):
        self.p.remove_at((i - 1) * 2)
        self.p.remove_at((i - 1) * 2)
    func getDegree(self):
        return len(self.p) // 2 - 1
    func evaluate(self, t):
        let q = self.p.copy()
        let n = len(q) // 2
        while n > 1:
            for i in range((n - 1) * 2):
                q[i] = q[i] * (1.0 - t) + q[i + 2] * t
            n -= 1
        return [q[0], q[1]]
    func render(self, depth = 5):
        let n = 1 << (depth ?? 5)
        let out = []
        for i in range(n + 1):
            out.extend(self.evaluate(i / n))
        return listed(out)
    func getDerivative(self):
        let n = len(self.p) // 2 - 1
        return BezierCurve([(self.p[i + 2] - self.p[i]) * n for i in range(n * 2)])
    func translate(self, x, y):
        for i in range(len(self.p)):
            self.p[i] += x if i % 2 == 0 else y
    func rotate(self, a, ox = 0, oy = 0):
        for i in range(len(self.p) // 2):
            let x = self.p[i * 2] - ox
            let y = self.p[i * 2 + 1] - oy
            self.p[i * 2] = x * mth.cos(a) - y * mth.sin(a) + ox
            self.p[i * 2 + 1] = x * mth.sin(a) + y * mth.cos(a) + oy
    func scale(self, s, ox = 0, oy = 0):
        for i in range(len(self.p)):
            let o = ox if i % 2 == 0 else oy
            self.p[i] = (self.p[i] - o) * s + o
    override func kinds(self):
        return ["BezierCurve", "Object"]

func flat(a):
    return _love.flat(a)
func m_isConvex(...pts):
    let p = flat(pts)
    let n = len(p) // 2
    let sign = 0
    for i in range(n):
        let a = i * 2
        let b = (i + 1) % n * 2
        let c = (i + 2) % n * 2
        let k = (p[b] - p[a]) * (p[c + 1] - p[b + 1]) - (p[b + 1] - p[a + 1]) * (p[c] - p[b])
        if k != 0:
            if sign != 0 and (k > 0) != (sign > 0):
                return false
            sign = 1 if k > 0 else -1
    return true
# ear clipping: a list of triangles [x1, y1, x2, y2, x3, y3]
func m_triangulate(...pts):
    let p = flat(pts)
    let n = len(p) // 2
    if n < 3:
        fail("Not a polygon")
    let area = 0.0
    for i in range(n):
        let j = (i + 1) % n
        area += p[i * 2] * p[j * 2 + 1] - p[j * 2] * p[i * 2 + 1]
    let idx = [i for i in range(n)]
    if area < 0:
        idx.reverse()
    let out = []
    let tries = 0
    let i = 0
    while len(idx) > 3:
        let m = len(idx)
        if tries > m:
            fail("Cannot triangulate polygon.")
        let a = idx[(i + m - 1) % m] * 2
        let b = idx[i % m] * 2
        let c = idx[(i + 1) % m] * 2
        let ear = (p[b] - p[a]) * (p[c + 1] - p[a + 1]) - (p[b + 1] - p[a + 1]) * (p[c] - p[a]) >= 0
        if ear:
            for k in idx:
                let q = k * 2
                if q != a and q != b and q != c and inside(p[q], p[q + 1], p[a], p[a + 1], p[b], p[b + 1], p[c], p[c + 1]):
                    ear = false
                    break
        if ear:
            out.append([p[a], p[a + 1], p[b], p[b + 1], p[c], p[c + 1]])
            idx.remove_at(i % m)
            tries = 0
            i = i % m
            if i >= len(idx):
                i = 0
        else:
            i = (i + 1) % m
            tries += 1
    out.append([p[idx[0] * 2], p[idx[0] * 2 + 1], p[idx[1] * 2], p[idx[1] * 2 + 1], p[idx[2] * 2], p[idx[2] * 2 + 1]])
    return listed(out)
func inside(x, y, ax, ay, bx, by, cx, cy):
    let a = (bx - ax) * (y - ay) - (by - ay) * (x - ax)
    let b = (cx - bx) * (y - by) - (cy - by) * (x - bx)
    let c = (ax - cx) * (y - cy) - (ay - cy) * (x - cx)
    return a >= 0 and b >= 0 and c >= 0
func to_linear(c):
    return c / 12.92 if c <= 0.04045 else mth.exp(mth.log((c + 0.055) / 1.055) * 2.4)
func to_gamma(c):
    return c * 12.92 if c <= 0.0031308 else 1.055 * mth.exp(mth.log(c) / 2.4) - 0.055

export const math = {
    random: (a = nil, b = nil) => rng.random(a, b),
    randomNormal: (d = 1.0, m = 0.0) => rng.randomNormal(d, m),
    setRandomSeed: (a, b = nil) => rng.setSeed(a, b),
    getRandomSeed: () => rng.getSeed(),
    getRandomState: () => rng.getState(),
    setRandomState: s => rng.setState(s),
    newRandomGenerator: (a = 0xCBBF7A44, b = 0x0139408D) => RandomGenerator(a, b),
    noise: (...a) => _love.noise(...a),
    newTransform: (...a) => Transform(...a),
    newBezierCurve: (...p) => BezierCurve(flat(p).copy()),
    isConvex: m_isConvex,
    triangulate: m_triangulate,
    gammaToLinear: (...c) => [to_linear(v) for v in flat(c)],
    linearToGamma: (...c) => [to_gamma(v) for v in flat(c)],
    colorFromBytes: (...c) => [v / 255.0 for v in c if v != nil],
    colorToBytes: (...c) => [mth.floor(v * 255.0 + 0.5) for v in c if v != nil]}
