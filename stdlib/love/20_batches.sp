# ---- sprite batches, text objects, meshes, particles ------------------------
func default_quad(t):
    return [0, 0, t.w, t.h]

# draw(f): with the renderer as the target, even when nothing in the state asks for it
func put_back(old):
    target = old
    rich = false
func with_rich(f):
    if rich:
        f()
        return
    let old = target
    go_rich()
    defer put_back(old)
    f()
# the checks of LÖVE before a texture is drawn, and the picture that goes with it
func paintable(t):
    if not t.readable:
        fail("Textures with non-readable formats cannot be drawn." if shader == nil else "Textures with non-readable formats cannot be sampled from in a shader.")
    if t.kind == "Canvas" and (len(rts) > 0 or rts_ds != nil) and is_active(t, nil):
        fail("Cannot render a Canvas to itself!")
    let want = "array" if t.dim == "array" and shader == nil else "2d"
    let compares = false
    if shader != nil:
        if shader.main == nil:
            return t.px
        want = shader.main[0]
        compares = shader.main[1]
    if want != t.dim:
        fail(f"Texture's type ({t.dim}) must match the type of the shader's main texture type ({want}).")
    if compares != (t.cmp != nil):
        fail("Depth comparison samplers in shaders can only be used with depth textures which have depth comparison set." if compares else "Depth textures which have depth comparison set can only be used with depth/shadow samplers in shaders.")
    return t.px

export class SpriteBatch extends Base:
    let tex = nil
    let data = []
    let extra = nil          # for each sprite: the size its quad refers to, and the layer; nil: all as the texture is
    let n = 0
    let size = 1000
    let color = nil
    let first = nil
    let count = nil
    let attached = nil
    func init(self, tex, size = 1000):
        self.tex = tex
        self.size = max2(size ?? 1000, 1)
        self.data = []
    func fill(self, at, a, layer = nil):
        let q = nil
        if len(a) > 0 and is_instance(a[0], Quad):
            q = a[0]
        elif len(a) > 1 and a[0] == nil and a[1] != nil:
            fail("bad argument #1 to 'add' (Quad expected, got nil)")
        let from_ = 0 if q == nil else 1
        let tex = self.tex
        let sw = tex.w
        let sh = tex.h
        let done = false
        if len(a) > from_ and is_instance(a[from_], Transform):
            a = decomposed(a[from_].m)
            from_ = 0
        if q != nil:
            sw = q.sw
            sh = q.sh
            done = _love.sprite(self.data, at, a, from_, q.x, q.y, q.w, q.h, self.color)
        else:
            done = _love.sprite(self.data, at, a, from_, 0, 0, sw, sh, self.color)
        if not done:
            for i in range(from_, min2(len(a), from_ + 9)):
                need_number(a[i], i + 1, "add")
        let z = layer ?? (q.layer if q != nil else 0)
        if self.extra == nil and (z != 0 or sw != self.tex.pw or sh != self.tex.ph):
            self.extra = []
            for i in range(self.n):
                self.extra.extend([self.tex.w, self.tex.h, 0])
        if self.extra != nil:
            if at * 3 >= len(self.extra):
                self.extra.extend([sw, sh, z])
            else:
                self.extra[at * 3] = sw
                self.extra[at * 3 + 1] = sh
                self.extra[at * 3 + 2] = z
    func check_layer(self, i):
        if self.tex.dim != "array":
            fail("addLayer can only be called on a SpriteBatch that uses an Array Texture!")
        if i < 1 or i > self.tex.layers:
            fail(f"Invalid layer: {i} (Texture has {self.tex.layers} layers)")
        return i - 1
    func add(self, q = nil, x = nil, y = nil, r = nil, sx = nil, sy = nil, ox = nil, oy = nil, kx = nil, ky = nil):
        let t = self.tex
        let n = self.n
        if not (is_instance(q, Quad) and self.extra == nil and self.color == nil and q.layer == 0 and q.sw == t.pw and q.sh == t.ph and _love.add_sprite(self.data, n, x, y, r, sx, sy, ox, oy, kx, ky, q.x, q.y, q.w, q.h)):
            self.add_any(q, x, y, r, sx, sy, ox, oy, kx, ky)
        n += 1
        self.n = n
        if n > self.size:
            self.size = n
        return n
    func add_any(self, ...a):
        while len(a) > 0 and a[len(a) - 1] == nil:
            a.pop()
        self.fill(self.n, a)
    func addLayer(self, layer, ...a):
        self.fill(self.n, a, self.check_layer(layer))
        self.n += 1
        self.size = max2(self.size, self.n)
        return self.n
    func check_id(self, id):
        if id < 1 or id > self.n:
            fail("Invalid sprite index: " .. id)
    func set(self, id, ...a):
        self.check_id(id)
        if len(a) == 0:
            a = [0, 0, 0, 0, 0]
        self.fill(id - 1, a)
    func setLayer(self, id, layer, ...a):
        self.check_id(id)
        self.fill(id - 1, a, self.check_layer(layer))
    func clear(self):
        self.data.clear()
        self.extra = nil
        self.n = 0
    func flush(self):
        return nil
    func setColor(self, r = nil, g = nil, b = nil, a = nil):
        self.color = nil if r == nil else [clamp1(v) for v in color4(r, g, b, a)]
    func getColor(self):
        return nil if self.color == nil else f32([mth.floor(v * 255) / 255.0 for v in f32(self.color)])      # LÖVE keeps bytes
    func getCount(self):
        return self.n
    func getBufferSize(self):
        return self.size
    func setTexture(self, t):
        if t.dim != self.tex.dim:
            fail("Texture must have the same texture type as the SpriteBatch's previous texture.")
        self.tex = t
    func getTexture(self):
        return self.tex
    func setDrawRange(self, start = nil, count = nil):
        if start != nil and (start < 1 or count <= 0):
            fail("Invalid draw range.")
        self.first = start
        self.count = count
    func getDrawRange(self):
        return [self.first, self.count] if self.first != nil else nil
    func attachAttribute(self, name, mesh):
        if mesh.attribute(name) == nil:
            fail(f"The specified mesh does not have a vertex attribute named '{name}'")
        if mesh.n < self.n * 4:
            fail(f"Mesh has too few vertices to be attached to this SpriteBatch (at least {self.n * 4} vertices are required)")
        self.attached ??= {}
        self.attached[name] = mesh
    func paint(self, c):
        let px = paintable(self.tex)
        if self.n == 0:
            return
        if not rich and (self.tex.fancy or self.extra != nil or self.attached != nil):
            with_rich(() => self.paint(target))
            return
        let data = self.data
        let extra = self.extra
        let n = self.n
        let from_ = 0
        if self.first != nil:
            from_ = min2(self.first - 1, n - 1)
            n = min2(self.count, n - from_)
            data = data[from_ * 17:(from_ + n) * 17]
            extra = extra[from_ * 3:(from_ + n) * 3] if extra != nil else nil
        if self.attached == nil:
            if extra != nil or self.tex.w != self.tex.pw:
                c.images(px, data, n, extra ?? [[self.tex.w, self.tex.h, 0][i % 3] for i in range(n * 3)])
            else:
                c.images(px, data, n)
            return
        # the corners of the sprites as vertices, with the attributes of other meshes
        let v = []
        let index = []
        for i in range(n):
            let d = data[i * 17:i * 17 + 17]
            let m = placed([1.0, 0.0, 0.0, 1.0, 0.0, 0.0], d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[8])
            let e = extra[i * 3:i * 3 + 3] if extra != nil else [self.tex.w, self.tex.h, 0]
            for k in range(4):
                let x = d[11] if k >= 2 else 0.0
                let y = d[12] if k % 2 == 1 else 0.0
                let [px_, py_] = through(m, x, y)
                v.extend([px_, py_, (d[9] + x) / e[0], (d[10] + y) / e[1], e[2], d[13], d[14], d[15], d[16]])
            index.extend([i * 4, i * 4 + 1, i * 4 + 2, i * 4 + 2, i * 4 + 1, i * 4 + 3])
        let at = [["VertexPosition", v, 0, 9, 2, false], ["VertexTexCoord", v, 2, 9, 3, false], ["VertexColor", v, 5, 9, 4, false]]
        for name, mesh in self.attached:
            let [off, comps] = mesh.attribute(name)
            at.append([name, mesh.verts[from_ * 4 * mesh.stride:], off, mesh.stride, comps, false])
        c.verts(px, false, at, n * 4, index, 1, 1)
    override func kinds(self):
        return ["SpriteBatch", "Drawable", "Object"]
func clamp1(v):
    return 0.0 if v < 0.0 else 1.0 if v > 1.0 else v
# x, y, r, sx, sy, ox, oy, kx, ky that place like the matrix m
func decomposed(m):
    if len(m) != 6:
        m = [m[0], m[1], m[4], m[5], m[12], m[13]]
    let sx = mth.sqrt(m[0] * m[0] + m[1] * m[1])
    if sx == 0.0:
        return [m[4], m[5], 0, 0, mth.sqrt(m[2] * m[2] + m[3] * m[3]), 0, 0, 0, 0]
    let r = mth.atan2(m[1], m[0])
    let c = m[0] / sx
    let s = m[1] / sx
    return [m[4], m[5], r, sx, -s * m[2] + c * m[3], 0, 0, (c * m[2] + s * m[3]) / sx, 0]

const MESH_MODES = ["fan", "strip", "triangles", "points"]
const PLAIN_FORMAT = [["VertexPosition", "float", 2], ["VertexTexCoord", "float", 2], ["VertexColor", "byte", 4]]
# vertices of any format; in the usual one a vertex is [x, y, u, v, r, g, b, a], the later ones optional
export class Mesh extends Base:
    let fmt = PLAIN_FORMAT
    let plain = true
    let stride = 8
    let scales = []               # for each number: 0 = as it is, else the largest whole number of its type
    let verts = []
    let n = 0
    let mode = "fan"
    let map = nil
    let tex = nil
    let index = nil
    let vbuf = nil               # verts and index as the renderer keeps them; nil: to be made
    let ibuf = nil
    let first = nil
    let count = nil
    let atts = nil                # attributes that are switched off or come from_ other meshes: name -> [mesh, name there, per instance, on]
    func init(self, v, mode, fmt = nil):
        self.mode = one_of("mesh draw mode", mode, MESH_MODES)
        self.fmt = fmt ?? PLAIN_FORMAT
        self.plain = fmt == nil
        self.stride = 0
        self.scales = []
        let seen = {}
        for f in self.fmt:
            let bytes = {"byte": 1, "unorm16": 2, "float": 4}[f[1]] ?? bad_enum("Mesh vertex data type name", f[1], ["byte", "unorm16", "float"])
            if f[2] <= 0 or f[2] > 4:
                fail(f"Number of vertex attribute components must be between 1 and 4 (got {f[2]})")
            if bytes * f[2] % 4 != 0:
                fail("Vertex attributes must have enough components to be a multiple of 32 bits.")
            if f[0] in seen:
                fail(f"Duplicate vertex attribute name: {f[0]}")
            seen[f[0]] = true
            for i in range(f[2]):
                self.scales.append(0.0 if bytes == 4 else 255.0 if bytes == 1 else 65535.0)
            self.stride += f[2]
        if is_instance(v, Data) or is_instance(v, ImageData):
            self.verts = self.unpacked(v)
            self.n = len(self.verts) // self.stride
            if self.n == 0:
                fail("Data size is too small for specified vertex attribute formats.")
            return
        self.n = to_int(v) if type(v) in ["int", "float"] else len(v)
        if self.n <= 0:
            fail(f"Invalid number of vertices ({self.n}).")
        self.verts = [0.0 for i in range(self.n * self.stride)]
        if type(v) not in ["int", "float"]:
            self.setVertices(v)
        elif self.plain:
            for i in range(self.n):
                for k in range(4, 8):
                    self.verts[i * 8 + k] = 1.0
    func unpacked(self, d):
        return _gl.unpack(_ldata.bytes(d.bytes_()), self.scales)
    # the numbers of a vertex as they are kept
    func one(self, v, at, from_, till):
        self.vbuf = nil
        for i in range(from_, till):
            let k = self.scales[i]
            let x = v[i - from_] if i - from_ < len(v) else nil
            if k == 0.0:
                self.verts[at + i] = x ?? 0.0
            else:
                self.verts[at + i] = to_int((clamp1(x) if x != nil else 1.0) * k) / k
    func setVertices(self, v, start = nil, count = nil):
        let from_ = to_int(start ?? 1) - 1
        if count != nil and count <= 0:
            fail("Vertex count must be greater than 0.")
        if from_ >= self.n or from_ < 0:
            fail(f"Invalid vertex start index (must be between 1 and {self.n})")
        self.index = nil
        self.vbuf = nil
        if is_instance(v, Data) or is_instance(v, ImageData):
            count ??= self.n - from_
            if from_ + count > self.n:
                fail(f"Too many vertices (expected at most {self.n - from_}, got {count})")
            let u = self.unpacked(v)
            for i in range(min2(len(u), count * self.stride)):
                self.verts[from_ * self.stride + i] = u[i]
            return
        v = _love.list(v)
        let many = min2(to_int(count ?? len(v)), len(v))
        if from_ + many > self.n:
            fail(f"Too many vertices (expected at most {self.n - from_}, got {many})")
        for i in range(many):
            self.one(_love.list(v[i]), (from_ + i) * self.stride, 0, self.stride)
    func at(self, i):
        if i < 1 or i > self.n:
            fail(f"Invalid vertex index: {to_int(i)}")
        return (to_int(i) - 1) * self.stride
    func setVertex(self, i, ...v):
        self.one(flat(v), self.at(i), 0, self.stride)
    func getVertex(self, i):
        let at = self.at(i)
        return self.verts[at:at + self.stride]
    func offset(self, k):
        if k < 1 or k > len(self.fmt):
            fail(f"Invalid vertex attribute index: {to_int(k)}")
        let off = 0
        for i in range(k - 1):
            off += self.fmt[i][2]
        return off
    func setVertexAttribute(self, i, k, ...v):
        let off = self.offset(k)
        self.one(flat(v), self.at(i), off, off + self.fmt[k - 1][2])
    func getVertexAttribute(self, i, k):
        let at = self.at(i) + self.offset(k)
        return self.verts[at:at + self.fmt[k - 1][2]]
    func attribute(self, name):          # its place in a vertex and its components
        let off = 0
        for f in self.fmt:
            if f[0] == name:
                return [off, f[2]]
            off += f[2]
        return nil
    func getVertexFormat(self):
        return listed([listed([f[0], f[1], f[2]]) for f in self.fmt])
    func own(self, name):
        let a = self.atts[name] if self.atts != nil else nil
        return a ?? ([self, name, false, true] if self.attribute(name) != nil else nil)
    func setAttributeEnabled(self, name, on):
        let a = self.own(name) ?? fail(f"Mesh does not have an attached vertex attribute named '{name}'")
        self.atts ??= {}
        self.atts[name] = [a[0], a[1], a[2], on]
    func isAttributeEnabled(self, name):
        return (self.own(name) ?? fail(f"Mesh does not have an attached vertex attribute named '{name}'"))[3]
    func attachAttribute(self, name, mesh, step = nil, as_name = nil):
        one_of("vertex attribute step", step ?? "pervertex", ["pervertex", "perinstance"])
        if mesh != self and mesh.atts != nil:
            for k, a in mesh.atts:
                if a[0] != mesh:
                    fail("Cannot attach a Mesh which has attached Meshes of its own.")
        if mesh.attribute(as_name ?? name) == nil:
            fail(f"The specified mesh does not have a vertex attribute named '{as_name ?? name}'")
        let old = self.own(name)
        self.atts ??= {}
        self.atts[name] = [mesh, as_name ?? name, step == "perinstance", old[3] if old != nil else true]
    func detachAttribute(self, name):
        let a = self.atts[name] if self.atts != nil else nil
        if a == nil or a[0] == self:
            return false
        delete(self.atts, name)
        return true
    func numbers(self):
        self.vbuf ??= _gl.buffer(self.verts)
        return self.vbuf
    func flush(self):
        return nil
    func getVertexCount(self):
        return self.n
    func setVertexMap(self, ...m):
        self.index = nil
        if len(m) == 0 or m[0] == nil:
            self.map = nil
            return
        if is_instance(m[0], Data):
            let wide_ = one_of("index data type", m[1], ["uint16", "uint32"]) == "uint32"
            let b = _ldata.bytes(m[0].bytes_())
            let k = 4 if wide_ else 2
            let c = m[2] if len(m) > 2 and m[2] != nil else len(b) // k
            if c < 1 or c * k > len(b):
                fail(f"Invalid index count: {c}")
            self.map = [b[i * k] + (b[i * k + 1] << 8) + ((b[i * k + 2] << 16) + (b[i * k + 3] << 24) if wide_ else 0) + 1 for i in range(c)]
            return
        let v = flat(m)
        for i in v:
            if i < 1 or i > self.n:
                fail(f"Invalid vertex map value: {i}")
        self.map = v
    func getVertexMap(self):
        return listed(self.map) if self.map != nil else nil
    func setTexture(self, t = nil):
        self.tex = t
    func getTexture(self):
        return self.tex
    func setDrawMode(self, m):
        self.mode = one_of("mesh draw mode", m, MESH_MODES)
        self.index = nil
    func getDrawMode(self):
        return self.mode
    func setDrawRange(self, start = nil, count = nil):
        if start != nil and (start < 1 or count <= 0):
            fail("Invalid draw range.")
        self.first = start
        self.count = count
        self.index = nil
    func getDrawRange(self):
        return [self.first, self.count] if self.first != nil else nil
    func indices(self):
        let order = [to_int(i) - 1 for i in self.map] if self.map != nil and len(self.map) > 0 else [i for i in range(self.n)]
        if self.first != nil:
            let from_ = min2(self.first - 1, len(order) - 1)
            order = order[from_:min2(len(order), from_ + self.count)]
        let out = []
        if self.mode == "triangles" or self.mode == "points":
            return order
        for i in range(2, len(order)):
            if self.mode == "fan":
                out.append(order[0])
                out.append(order[i - 1])
                out.append(order[i])
            elif i % 2 == 0:
                out.append(order[i - 2])
                out.append(order[i - 1])
                out.append(order[i])
            else:
                out.append(order[i - 1])
                out.append(order[i - 2])
                out.append(order[i])
        return out
    func paint(self, c, instances = 1):
        if instances <= 0:
            return
        let px = paintable(self.tex) if self.tex != nil else nil
        if self.index == nil:
            self.index = self.indices()
            self.ibuf = nil
        if not rich:
            if self.plain and self.atts == nil and self.mode != "points" and cull == "none" and instances == 1 and (self.tex == nil or not self.tex.fancy):
                c.mesh(px, self.verts, self.index)
            else:
                with_rich(() => self.paint(target, instances))
            return
        let at = []
        let placed_ = false
        for f in self.fmt:
            if self.atts == nil or f[0] not in self.atts:
                let [off, comps] = self.attribute(f[0])
                at.append([f[0], self.numbers(), off, self.stride, comps, false])
                placed_ = placed_ or f[0] == "VertexPosition"
        for name, a in self.atts ?? {}:
            if a[3]:
                let [off, comps] = a[0].attribute(a[1])
                at.append([name, a[0].numbers(), off, a[0].stride, comps, a[2]])
                placed_ = placed_ or name == "VertexPosition"
        if not placed_:
            fail("Mesh must have an enabled VertexPosition attribute to be drawn.")
        if cull != "none":
            raster_state(cull)
        self.ibuf ??= _gl.indices(self.index)
        c.verts(px, self.mode == "points", at, self.n, self.ibuf, instances, point_size)
        if cull != "none":
            raster_state("none")
    override func kinds(self):
        return ["Mesh", "Drawable", "Object"]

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

export class ParticleSystem extends Base:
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
        return a if a == b else a + _love.random() * (b - a)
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
        let px = paintable(self.tex)
        if len(self.list) == 0:
            return
        if not rich and (self.tex.fancy or len(self.quads) > 0 and (self.quads[0].sw != self.tex.pw or self.quads[0].sh != self.tex.ph)):
            with_rich(() => self.paint(target))
            return
        let data = []
        let extra = [] if rich else nil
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
            let ref = [self.tex.w, self.tex.h, 0]
            if len(self.quads) > 0:
                let u = self.quads[min2(to_int(t * len(self.quads)), len(self.quads) - 1)]
                q = [u.x, u.y, u.w, u.h]
                ref = [u.sw, u.sh, u.layer]
            if extra != nil:
                extra.extend(ref)
            data.extend([p.x, p.y, r, s, s, ox, oy, 0, 0, q[0], q[1], q[2], q[3], col[0], col[1], col[2], col[3]])
        if extra != nil:
            c.images(px, data, len(self.list), extra)
        else:
            c.images(px, data, len(self.list))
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
        return f32(self.rate)
    func setPosition(self, x, y):
        self.x = x
        self.y = y
    func moveTo(self, x, y):
        self.x = x
        self.y = y
    func getPosition(self):
        return f32([self.x, self.y])
    func setEmitterLifetime(self, t):
        self.emitter = numf(t)
        self.left = self.emitter
    func getEmitterLifetime(self):
        return f32(self.emitter)
    func setParticleLifetime(self, a, b = nil):
        self.pl = [numf(a), numf(b ?? a)]
    func getParticleLifetime(self):
        return f32(self.pl)
    func setEmissionArea(self, kind = "none", dx = 0, dy = 0, angle = 0, relative = false):
        self.area = [kind ?? "none", numf(dx ?? 0), numf(dy ?? 0), numf(angle ?? 0), relative ?? false]
    func getEmissionArea(self):
        return f32(self.area)
    func getAreaSpread(self):
        return self.area[0:3]
    func setAreaSpread(self, kind = "none", dx = 0, dy = 0):
        self.setEmissionArea(kind, dx, dy)
    func setDirection(self, d):
        self.dir = numf(d)
    func getDirection(self):
        return f32(self.dir)
    func setSpread(self, s):
        self.spread = numf(s)
    func getSpread(self):
        return f32(self.spread)
    func setSpeed(self, a, b = nil):
        self.speed = [numf(a), numf(b ?? a)]
    func getSpeed(self):
        return f32(self.speed)
    func setLinearAcceleration(self, x0, y0, x1 = nil, y1 = nil):
        self.lin = [numf(x0), numf(y0), numf(x1 ?? x0), numf(y1 ?? y0)]
    func getLinearAcceleration(self):
        return f32(self.lin)
    func setRadialAcceleration(self, a, b = nil):
        self.radial = [numf(a), numf(b ?? a)]
    func getRadialAcceleration(self):
        return f32(self.radial)
    func getTangentialAcceleration(self):
        return f32(self.tangent)
    func getLinearDamping(self):
        return f32(self.damping)
    func setTangentialAcceleration(self, a, b = nil):
        self.tangent = [numf(a), numf(b ?? a)]
    func setLinearDamping(self, a, b = nil):
        self.damping = [numf(a), numf(b ?? a)]
    func setSizes(self, ...s):
        self.sizes = [numf(v) for v in s]
    func getSizes(self):
        return f32(self.sizes)
    func setSizeVariation(self, v):
        self.size_var = numf(v)
    func getSizeVariation(self):
        return f32(self.size_var)
    func setRotation(self, a, b = nil):
        self.rotation = [numf(a), numf(b ?? a)]
    func getRotation(self):
        return f32(self.rotation)
    func setSpin(self, a, b = nil):
        self.spin = [numf(a), numf(b ?? a)]
    func getSpin(self):
        return f32(self.spin)
    func setSpinVariation(self, v):
        self.spin_var = numf(v)
    func getSpinVariation(self):
        return f32(self.spin_var)
    func setOffset(self, x, y):
        self.off = [x, y]
    func getOffset(self):
        return f32(self.off ?? [self.tex.w / 2.0, self.tex.h / 2.0])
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
        return [listed(f32(c)) for c in self.colors]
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
    override func kinds(self):
        return ["ParticleSystem", "Drawable", "Object"]
