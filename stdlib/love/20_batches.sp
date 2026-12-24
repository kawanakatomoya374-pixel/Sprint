# ---- sprite batches, text objects, meshes, particles ------------------------
func default_quad(t):
    return [0, 0, t.w, t.h]

export class SpriteBatch:
    let tex = nil
    let data = []
    let n = 0
    let color = [1, 1, 1, 1]
    func init(self, tex):
        self.tex = tex
        self.data = []
        self.color = [1, 1, 1, 1]
    func fill(self, at, a):
        let q = nil
        if len(a) > 0 and is_instance(a[0], Quad):
            q = a[0]
            a = a[1:]
        let v = [0, 0, 0, 1, nil, 0, 0, 0, 0]
        for i in range(min2(len(a), 9)):
            if a[i] != nil:
                v[i] = a[i]
        v[4] ??= v[3]
        let r = [q.x, q.y, q.w, q.h] if q != nil else default_quad(self.tex)
        let e = v + r + self.color
        if at * 17 >= len(self.data):
            self.data.extend(e)
        else:
            for i in range(17):
                self.data[at * 17 + i] = e[i]
    func add(self, ...a):
        self.fill(self.n, a)
        self.n += 1
        return self.n
    func set(self, id, ...a):
        if id < 1 or id > self.n:
            fail("Invalid sprite index: " .. id)
        self.fill(id - 1, a)
    func clear(self):
        self.data.clear()
        self.n = 0
    func flush(self):
        return nil
    func setColor(self, r = nil, g = nil, b = nil, a = nil):
        self.color = [1, 1, 1, 1] if r == nil else color4(r, g, b, a)
    func getColor(self):
        return self.color
    func getCount(self):
        return self.n
    func getBufferSize(self):
        return max2(self.n, 1000)
    func setTexture(self, t):
        self.tex = t
    func getTexture(self):
        return self.tex
    func paint(self, c):
        c.images(self.tex.px, self.data, self.n)
    func type(self):
        return "SpriteBatch"
    func typeOf(self, n):
        return n in ["SpriteBatch", "Drawable", "Object"]
    func release(self):
        return true

# lines of (possibly coloured) text laid out as print / printf do
func layout(font, s, limit, align):
    if type(s) == "table":
        s = _love.list(s)
    if limit == nil and type(s) != "array":
        return font.run_of(to_string(s))
    let run = Run()
    let step = to_int(font.height * font.spacing + 0.5)
    let y = 0
    if type(s) != "array":
        let key = to_string(s) .. "\u{1}" .. to_string(limit) .. "\u{1}" .. align
        let known = font.cache[key]
        if known != nil:
            return known
        let lines = font.wrap(s, limit)[1]
        for i in range(len(lines)):
            let line = lines[i].trim_end()
            let w = font.measure(line)
            let x = 0
            let extra = 0
            if align == "center":
                x = mth.floor((limit - w) / 2.0)
            elif align == "right":
                x = mth.floor(limit - w)
            elif align == "justify" and i < len(lines) - 1 and " " in line:
                extra = mth.floor((limit - w) / line.count(" "))
            run.width = max2(run.width, font.lay(run, line, x, y, extra, 1, 1, 1, 1))
            y += step
        font.cache[key] = run
        return run
    # coloured: the colours follow the characters through the line breaks
    let marks = []
    let cur = [1, 1, 1, 1]
    for v in s:
        if type(v) == "array":
            cur = color4(v[0], v[1], v[2], v[3] if len(v) > 3 else nil)
        else:
            for cp in to_string(v).codepoints():
                marks.append([cp, cur])
    let lines = font.wrap(s, limit)[1] if limit != nil else plain(s).split("\n")
    let at = 0
    for line in lines:
        let w = font.measure(line.trim_end())
        let x = 0
        if align == "center":
            x = mth.floor((limit - w) / 2.0)
        elif align == "right":
            x = mth.floor(limit - w)
        let prev = nil
        for cp in line.codepoints():
            while at < len(marks) and marks[at][0] != cp:
                at += 1
            let k = marks[at][1] if at < len(marks) else cur
            at += 1
            let gl = font.glyph(cp)
            if prev != nil:
                x += font.kern(prev, gl)
            run.add(gl, x, y, k[0], k[1], k[2], k[3])
            x += gl.adv
            prev = gl
        run.width = max2(run.width, x)
        y += step
    return run

export class Text:
    let font = nil
    let parts = []
    let lines = 1
    func init(self, font, s):
        self.font = font
        self.parts = []
        if s != nil:
            self.set(s)
    func set(self, s):
        self.parts = [[layout(self.font, s, nil, "left"), 0, 0, 0, 1, 1, 0, 0, 0, 0]]
        self.lines = plain(s).count("\n") + 1
    func setf(self, s, limit, align = "left"):
        self.parts = [[layout(self.font, s, limit, align), 0, 0, 0, 1, 1, 0, 0, 0, 0]]
        self.lines = len(self.font.wrap(s, limit)[1])
    func add(self, s, x = 0, y = 0, r = 0, sx = 1, sy = nil, ox = 0, oy = 0, kx = 0, ky = 0):
        self.parts.append([layout(self.font, s, nil, "left"), x ?? 0, y ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0])
        return len(self.parts)
    func addf(self, s, limit, align = "left", x = 0, y = 0, r = 0, sx = 1, sy = nil, ox = 0, oy = 0, kx = 0, ky = 0):
        self.parts.append([layout(self.font, s, limit, align), x ?? 0, y ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0])
        return len(self.parts)
    func clear(self):
        self.parts = []
    func getWidth(self, i = nil):
        let w = 0
        for p in self.parts:
            w = max2(w, p[0].width)
        return w
    func getHeight(self, i = nil):
        return self.lines * self.font.height if len(self.parts) > 0 else 0
    func getDimensions(self, i = nil):
        return [self.getWidth(), self.getHeight()]
    func getFont(self):
        return self.font
    func setFont(self, f):
        self.font = f
    func paint(self, c):
        for p in self.parts:
            with_place(p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], () => p[0].draw(c))
    func type(self):
        return "Text"
    func typeOf(self, n):
        return n in ["Text", "Drawable", "Object"]
    func release(self):
        return true

# triangles; a vertex is [x, y, u, v, r, g, b, a] (the later ones optional), as LÖVE's default vertex format
export class Mesh:
    let verts = []
    let mode = "fan"
    let map = nil
    let tex = nil
    let index = nil
    let first = 0
    let count = nil
    func init(self, v, mode):
        self.mode = mode
        self.verts = []
        if type(v) == "int":
            for i in range(v * 8):
                self.verts.append(1.0 if i % 8 >= 4 else 0.0)
        else:
            self.setVertices(v)
        if mode not in ["fan", "strip", "triangles", "points"]:
            fail("Invalid mesh draw mode: " .. to_string(mode))
    func one(self, v):
        let out = [0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0]
        for i in range(min2(8, len(v))):
            if v[i] != nil:
                out[i] = v[i]
        return out
    func setVertices(self, v, start = 1, count = nil):
        v = _love.list(v)
        start ??= 1
        for i in range(count ?? len(v)):
            let e = self.one(v[i])
            let at = (start - 1 + i) * 8
            if at >= len(self.verts):
                self.verts.extend(e)
            else:
                for k in range(8):
                    self.verts[at + k] = e[k]
        self.index = nil
    func setVertex(self, i, ...v):
        let e = self.one(flat(v))
        for k in range(8):
            self.verts[(i - 1) * 8 + k] = e[k]
    func getVertex(self, i):
        return self.verts[(i - 1) * 8:i * 8]
    func getVertexCount(self):
        return len(self.verts) // 8
    func setVertexMap(self, ...m):
        self.map = flat(m) if len(m) > 0 and m[0] != nil else nil
        self.index = nil
    func getVertexMap(self):
        return listed(self.map)
    func setTexture(self, t = nil):
        self.tex = t
    func getTexture(self):
        return self.tex
    func setDrawMode(self, m):
        self.mode = m
        self.index = nil
    func getDrawMode(self):
        return self.mode
    func setDrawRange(self, start = nil, count = nil):
        self.first = 0 if start == nil else start - 1
        self.count = count
        self.index = nil
    func indices(self):
        let order = [i - 1 for i in self.map] if self.map != nil else [i for i in range(len(self.verts) // 8)]
        order = order[self.first:min2(len(order), self.first + (self.count ?? len(order)))]
        let out = []
        if self.mode == "triangles":
            return order
        for i in range(2, len(order)):
            out.extend([order[0], order[i - 1], order[i]] if self.mode == "fan" else [order[i - 2], order[i - 1], order[i]])
        return out
    func paint(self, c):
        if self.mode == "points":
            for i in range(len(self.verts) // 8):
                c.points([self.verts[i * 8], self.verts[i * 8 + 1]], point_size)
            return
        self.index ??= self.indices()
        c.mesh(self.tex.px if self.tex != nil else nil, self.verts, self.index)
    func type(self):
        return "Mesh"
    func typeOf(self, n):
        return n in ["Mesh", "Drawable", "Object"]
    func release(self):
        return true

class Particle:
    let life = 0.0
    let total = 0.0
    let x = 0.0
    let y = 0.0
    let ox = 0.0
    let oy = 0.0
    let vx = 0.0
    let vy = 0.0
    let ax = 0.0
    let ay = 0.0
    let ra = 0.0
    let ta = 0.0
    let damp = 0.0
    let rot = 0.0
    let spin0 = 0.0
    let spin1 = 0.0
    let so = 0.0
    let sv = 1.0

export class ParticleSystem:
    let tex = nil
    let max = 0
    let list = []
    let active = true
    let rate = 0.0
    let owed = 0.0
    let x = 0.0
    let y = 0.0
    let life = 0.0
    let area = ["none", 0.0, 0.0, 0.0, false]
    let emitter = -1.0
    let left = -1.0
    let pl = [0.0, 0.0]
    let dir = 0.0
    let spread = 0.0
    let speed = [0.0, 0.0]
    let lin = [0.0, 0.0, 0.0, 0.0]
    let radial = [0.0, 0.0]
    let tangent = [0.0, 0.0]
    let damping = [0.0, 0.0]
    let sizes = [1.0]
    let size_var = 0.0
    let rotation = [0.0, 0.0]
    let spin = [0.0, 0.0]
    let spin_var = 0.0
    let off = nil
    let colors = [[1.0, 1.0, 1.0, 1.0]]
    let quads = []
    let relative = false
    let order = "top"
    func init(self, tex, max):
        self.tex = tex
        self.max = max
        self.list = []
        self.quads = []
    func rnd(self, a, b):
        return a if a == b else a + _love.rand(rng.state) * (b - a)
    func emit(self, n):
        for i in range(n):
            if len(self.list) >= self.max:
                return
            let p = Particle()
            p.total = self.rnd(self.pl[0], self.pl[1])
            p.life = p.total
            p.x = self.x
            p.y = self.y
            let dir = self.dir + self.rnd(-0.5, 0.5) * self.spread
            let kind = self.area[0]
            let dx = 0.0
            let dy = 0.0
            if kind == "uniform":
                dx = self.rnd(-self.area[1], self.area[1])
                dy = self.rnd(-self.area[2], self.area[2])
            elif kind == "normal":
                dx = rng.randomNormal(self.area[1])
                dy = rng.randomNormal(self.area[2])
            elif kind == "ellipse" or kind == "borderellipse":
                let t = self.rnd(0.0, 2 * mth.pi)
                let r = mth.sqrt(self.rnd(0.0, 1.0)) if kind == "ellipse" else 1.0
                dx = mth.cos(t) * r * self.area[1]
                dy = mth.sin(t) * r * self.area[2]
            elif kind == "borderrectangle":
                let k = self.rnd(0.0, 1.0) * (self.area[1] + self.area[2]) * 4
                let ww = self.area[1] * 2
                let hh = self.area[2] * 2
                if k < ww:
                    dx = k - self.area[1]
                    dy = -self.area[2]
                elif k < ww + hh:
                    dx = self.area[1]
                    dy = k - ww - self.area[2]
                elif k < ww * 2 + hh:
                    dx = k - ww - hh - self.area[1]
                    dy = self.area[2]
                else:
                    dx = -self.area[1]
                    dy = k - ww * 2 - hh - self.area[2]
            if kind != "none":
                let ca = mth.cos(self.area[3])
                let sa = mth.sin(self.area[3])
                p.x += dx * ca - dy * sa
                p.y += dx * sa + dy * ca
                if self.area[4]:
                    dir += mth.atan2(dy, dx)
            p.ox = self.x
            p.oy = self.y
            let v = self.rnd(self.speed[0], self.speed[1])
            p.vx = mth.cos(dir) * v
            p.vy = mth.sin(dir) * v
            p.ax = self.rnd(self.lin[0], self.lin[2])
            p.ay = self.rnd(self.lin[1], self.lin[3])
            p.ra = self.rnd(self.radial[0], self.radial[1])
            p.ta = self.rnd(self.tangent[0], self.tangent[1])
            p.damp = self.rnd(self.damping[0], self.damping[1])
            p.sv = 1.0 - self.rnd(0.0, 1.0) * self.size_var
            p.so = self.rnd(0.0, 1.0) * self.size_var
            p.rot = self.rnd(self.rotation[0], self.rotation[1])
            p.spin0 = self.spin[0] * (1.0 + self.rnd(-0.5, 0.5) * self.spin_var)
            p.spin1 = self.spin[1] * (1.0 + self.rnd(-0.5, 0.5) * self.spin_var)
            if self.order == "bottom":
                self.list.insert(0, p)
            elif self.order == "random":
                self.list.insert(to_int(self.rnd(0.0, 1.0) * (len(self.list) + 1)), p)
            else:
                self.list.append(p)
    func update(self, dt):
        let keep = 0
        let ps = self.list
        for i in range(len(ps)):
            let p = ps[i]
            p.life -= dt
            if p.life <= 0:
                continue
            let rx = p.x - p.ox
            let ry = p.y - p.oy
            let d = mth.sqrt(rx * rx + ry * ry)
            if d > 0:
                rx /= d
                ry /= d
            p.vx += (p.ax + rx * p.ra - ry * p.ta) * dt
            p.vy += (p.ay + ry * p.ra + rx * p.ta) * dt
            if p.damp != 0.0:
                p.vx *= 1.0 / (1.0 + p.damp * dt)
                p.vy *= 1.0 / (1.0 + p.damp * dt)
            p.x += p.vx * dt
            p.y += p.vy * dt
            let t = 1.0 - p.life / p.total
            p.rot += (p.spin0 * (1.0 - t) + p.spin1 * t) * dt
            ps[keep] = p
            keep += 1
        while len(ps) > keep:
            ps.pop()
        if self.active:
            if self.rate > 0:
                self.owed += dt * self.rate
                let n = to_int(self.owed)
                self.owed -= n
                self.emit(n)
            if self.left >= 0:
                self.left -= dt
                if self.left < 0:
                    self.stop()
    func paint(self, c):
        let data = []
        let ox = self.off[0] if self.off != nil else self.tex.w / 2.0
        let oy = self.off[1] if self.off != nil else self.tex.h / 2.0
        let ns = len(self.sizes)
        let nc = len(self.colors)
        for p in self.list:
            let t = 1.0 - p.life / p.total
            let s = self.sizes[0]
            if ns > 1:
                let k = (p.so + t * p.sv) * (ns - 1)
                let i = min2(to_int(k), ns - 1)
                let j = min2(i + 1, ns - 1)
                s = self.sizes[i] * (1.0 - (k - i)) + self.sizes[j] * (k - i)
            let col = self.colors[0]
            if nc > 1:
                let k = t * (nc - 1)
                let i = min2(max2(to_int(k), 0), nc - 1)
                let j = min2(i + 1, nc - 1)
                let f = k - i
                let a = self.colors[i]
                let b = self.colors[j]
                col = [a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f, a[3] + (b[3] - a[3]) * f]
            let r = p.rot + (mth.atan2(p.vy, p.vx) if self.relative else 0.0)
            let q = [0, 0, self.tex.w, self.tex.h]
            if len(self.quads) > 0:
                let u = self.quads[min2(to_int(t * len(self.quads)), len(self.quads) - 1)]
                q = [u.x, u.y, u.w, u.h]
            data.extend([p.x, p.y, r, s, s, ox, oy, 0, 0, q[0], q[1], q[2], q[3], col[0], col[1], col[2], col[3]])
        c.images(self.tex.px, data, len(self.list))
    func start(self):
        self.active = true
        self.left = self.emitter
    func stop(self):
        self.active = false
        self.left = self.emitter
        self.owed = 0.0
    func pause(self):
        self.active = false
    func reset(self):
        self.list = []
        self.left = self.emitter
        self.owed = 0.0
    func clone(self):
        let o = ParticleSystem(self.tex, self.max)
        o.rate = self.rate
        o.x = self.x
        o.y = self.y
        o.area = self.area
        o.emitter = self.emitter
        o.left = self.emitter
        o.pl = self.pl
        o.dir = self.dir
        o.spread = self.spread
        o.speed = self.speed
        o.lin = self.lin
        o.radial = self.radial
        o.tangent = self.tangent
        o.damping = self.damping
        o.sizes = self.sizes
        o.size_var = self.size_var
        o.rotation = self.rotation
        o.spin = self.spin
        o.spin_var = self.spin_var
        o.off = self.off
        o.colors = self.colors
        o.quads = self.quads
        o.relative = self.relative
        o.order = self.order
        return o
    func isActive(self):
        return self.active
    func isPaused(self):
        return not self.active and self.left < self.emitter
    func isStopped(self):
        return not self.active and self.left >= self.emitter
    func getCount(self):
        return len(self.list)
    func getBufferSize(self):
        return self.max
    func setBufferSize(self, n):
        self.max = n
    func setTexture(self, t):
        self.tex = t
    func getTexture(self):
        return self.tex
    func setEmissionRate(self, r):
        self.rate = numf(r)
    func getEmissionRate(self):
        return self.rate
    func setPosition(self, x, y):
        self.x = x
        self.y = y
    func moveTo(self, x, y):
        self.x = x
        self.y = y
    func getPosition(self):
        return [self.x, self.y]
    func setEmitterLifetime(self, t):
        self.emitter = numf(t)
        self.left = self.emitter
    func getEmitterLifetime(self):
        return self.emitter
    func setParticleLifetime(self, a, b = nil):
        self.pl = [numf(a), numf(b ?? a)]
    func getParticleLifetime(self):
        return self.pl
    func setEmissionArea(self, kind = "none", dx = 0, dy = 0, angle = 0, relative = false):
        self.area = [kind ?? "none", numf(dx ?? 0), numf(dy ?? 0), numf(angle ?? 0), relative ?? false]
    func getEmissionArea(self):
        return self.area
    func setAreaSpread(self, kind = "none", dx = 0, dy = 0):
        self.setEmissionArea(kind, dx, dy)
    func setDirection(self, d):
        self.dir = numf(d)
    func getDirection(self):
        return self.dir
    func setSpread(self, s):
        self.spread = numf(s)
    func getSpread(self):
        return self.spread
    func setSpeed(self, a, b = nil):
        self.speed = [numf(a), numf(b ?? a)]
    func getSpeed(self):
        return self.speed
    func setLinearAcceleration(self, x0, y0, x1 = nil, y1 = nil):
        self.lin = [numf(x0), numf(y0), numf(x1 ?? x0), numf(y1 ?? y0)]
    func getLinearAcceleration(self):
        return self.lin
    func setRadialAcceleration(self, a, b = nil):
        self.radial = [numf(a), numf(b ?? a)]
    func setTangentialAcceleration(self, a, b = nil):
        self.tangent = [numf(a), numf(b ?? a)]
    func setLinearDamping(self, a, b = nil):
        self.damping = [numf(a), numf(b ?? a)]
    func setSizes(self, ...s):
        self.sizes = [numf(v) for v in s]
    func getSizes(self):
        return self.sizes
    func setSizeVariation(self, v):
        self.size_var = numf(v)
    func getSizeVariation(self):
        return self.size_var
    func setRotation(self, a, b = nil):
        self.rotation = [numf(a), numf(b ?? a)]
    func getRotation(self):
        return self.rotation
    func setSpin(self, a, b = nil):
        self.spin = [numf(a), numf(b ?? a)]
    func getSpin(self):
        return self.spin
    func setSpinVariation(self, v):
        self.spin_var = numf(v)
    func getSpinVariation(self):
        return self.spin_var
    func setOffset(self, x, y):
        self.off = [x, y]
    func getOffset(self):
        return self.off ?? [self.tex.w / 2.0, self.tex.h / 2.0]
    func setColors(self, ...c):
        self.colors = []
        c = _love.list(c)
        if type(c[0]) == "array":
            for v in c:
                self.colors.append([numf(v[0]), numf(v[1]), numf(v[2]), numf(v[3]) if len(v) > 3 else 1.0])
        else:
            for i in range(len(c) // 4):
                self.colors.append([numf(v) for v in c[i * 4:i * 4 + 4]])
    func getColors(self):
        return self.colors
    func setQuads(self, ...q):
        self.quads = flat(q)
    func getQuads(self):
        return listed(self.quads)
    func setRelativeRotation(self, on):
        self.relative = on
    func hasRelativeRotation(self):
        return self.relative
    func setInsertMode(self, m):
        self.order = m
    func getInsertMode(self):
        return self.order
    func type(self):
        return "ParticleSystem"
    func typeOf(self, n):
        return n in ["ParticleSystem", "Drawable", "Object"]
    func release(self):
        return true
