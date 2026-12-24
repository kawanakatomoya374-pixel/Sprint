# ---- love.graphics ----------------------------------------------------------
func color4(r, g = nil, b = nil, a = nil):
    if g == nil:
        r = _love.list(r)
        return [r[0], r[1], r[2], (r[3] if len(r) > 3 else nil) ?? 1.0]
    return [r, g, b, a ?? 1.0]
func use_matrix(m):
    mat = m
    target.set_matrix(m[0], m[1], m[2], m[3], m[4], m[5])
# bring a render target to the current state
func sync():
    let c = target
    c.set_color(color[0], color[1], color[2], color[3])
    c.set_matrix(mat[0], mat[1], mat[2], mat[3], mat[4], mat[5])
    apply_blend()
    apply_line()
    apply_scissor()
func apply_line():
    target.set_line(line_width, 0 if line_join == "none" else 1 if line_join == "bevel" else 2, line_style == "smooth")
func apply_scissor():
    if scissor == nil:
        target.clear_clip()
    else:
        target.set_clip(scissor[0], scissor[1], scissor[2], scissor[3])
func apply_blend():
    let pm = blend[1] == "premultiplied"
    let name = blend[0]
    match blend[0]:
        case "alpha" | "add" | "subtract" | "replace":
            name = blend[0] .. "_pm" if pm else blend[0]
        case "multiply" | "screen" | "lighten" | "darken":
            pass
        case _:
            if blend[0] == "none":
                name = "replace_pm"
            else:
                fail("Invalid blend mode: " .. to_string(blend[0]))
    target.set_blend(name)
# run f with the coordinate system moved as the arguments of draw() say
func with_place(x, y, r, sx, sy, ox, oy, kx, ky, f):
    let old = mat
    use_matrix(placed(old, x, y, r, sx, sy, ox, oy, kx, ky))
    f()
    use_matrix(old)

func g_setColor(r, g = nil, b = nil, a = nil):
    if g == nil:
        r = _love.list(r)
        a = r[3] if len(r) > 3 else nil
        b = r[2]
        g = r[1]
        r = r[0]
    color = [r, g, b, a ?? 1.0]
    target.set_color(r, g, b, a ?? 1.0)
func g_getColor():
    return color
func g_setBackgroundColor(r, g = nil, b = nil, a = nil):
    back = color4(r, g, b, a)
func g_getBackgroundColor():
    return back
func g_clear(...a):
    if len(a) == 0 or type(a[0]) == "bool":
        target.clear_rgba(0, 0, 0, 0)
    else:
        let c = color4(a[0], a[1] if len(a) > 1 else nil, a[2] if len(a) > 2 else nil, a[3] if len(a) > 3 and type(a[3]) != "bool" else nil)
        target.clear_rgba(c[0], c[1], c[2], c[3])
func filled(mode):
    if mode == "fill":
        return true
    if mode != "line":
        fail("Invalid draw mode: " .. to_string(mode))
    return false

func g_rectangle(mode, x, y, w, h, rx = nil, ry = nil, seg = nil):
    target.shape(filled(mode), 0, x, y, w, h, rx ?? 0, ry ?? rx ?? 0)
func g_circle(mode, x, y, r, seg = nil):
    if seg != nil:
        g_ellipse(mode, x, y, r, r, seg)
    else:
        target.shape(filled(mode), 1, x, y, r, r, 0, 0)
func g_ellipse(mode, x, y, rx, ry = nil, seg = nil):
    ry ??= rx
    if seg == nil:
        target.shape(filled(mode), 1, x, y, rx, ry, 0, 0)
        return
    let p = []
    for i in range(seg):
        let t = 2.0 * mth.pi * i / seg
        p.append(x + rx * mth.cos(t))
        p.append(y + ry * mth.sin(t))
    target.poly(filled(mode), p, true)
func g_arc(mode, ...a):
    let form = 0
    if type(a[0]) == "string":
        form = 1 if a[0] == "open" else 2 if a[0] == "closed" else 0
        a = a[1:]
    target.shape(filled(mode), 2, a[0], a[1], a[2], a[3], a[4], form)
func g_line(...p):
    target.poly(false, flat(p), false)
func g_polygon(mode, ...p):
    target.poly(filled(mode), flat(p), true)
func g_points(...p):
    let q = flat(p)
    if len(q) > 0 and type(q[0]) == "array":      # {{x, y, r, g, b, a}, ...}
        for v in q:
            if len(v) > 2:
                target.set_color(v[2] * color[0], v[3] * color[1], v[4] * color[2], (v[5] if len(v) > 5 else 1.0) * color[3])
            target.points([v[0], v[1]], point_size)
        target.set_color(color[0], color[1], color[2], color[3])
    else:
        target.points(q, point_size)

func g_draw(d, a = nil, b = nil, r = nil, sx = nil, sy = nil, ox = nil, oy = nil, kx = nil, ky = nil, last = nil):
    let q = nil
    if is_instance(a, Quad):
        q = a
        a = b
        b = r
        r = sx
        sx = sy
        sy = ox
        ox = oy
        oy = kx
        kx = ky
        ky = last
    elif is_instance(a, Transform):
        let old = mat
        use_matrix(product(old, a.m))
        g_draw(d)
        use_matrix(old)
        return
    if is_instance(d, Texture):
        if q != nil:
            target.image(d.px, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, q.x, q.y, q.w, q.h)
        else:
            target.image(d.px, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, 0, 0, d.w, d.h)
        return
    if q != nil:
        fail("Drawable is not a texture")
    if d == nil:
        fail("bad argument #1 to 'draw' (Drawable expected, got nil)")
    with_place(a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, () => d.paint(target))

func text_at(run, x, y, r, sx, sy, ox, oy, kx, ky):
    if is_instance(x, Transform):
        let old = mat
        use_matrix(product(old, x.m))
        run.draw(target)
        use_matrix(old)
        return
    x ??= 0
    y ??= 0
    if r == nil and sx == nil and ox == nil and oy == nil and kx == nil and ky == nil:
        # moved only: the matrix with another origin
        let m = mat
        target.set_matrix(m[0], m[1], m[2], m[3], m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5])
        run.draw(target)
        target.set_matrix(m[0], m[1], m[2], m[3], m[4], m[5])
        return
    with_place(x, y, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, () => run.draw(target))
func g_print(s, x = nil, y = nil, r = nil, sx = nil, sy = nil, ox = nil, oy = nil, kx = nil, ky = nil, last = nil):
    let f = g_getFont()
    if is_instance(x, Font):
        f = x
        x = y
        y = r
        r = sx
        sx = sy
        sy = ox
        ox = oy
        oy = kx
        kx = ky
        ky = last
    text_at(layout(f, s, nil, "left"), x, y, r, sx, sy, ox, oy, kx, ky)
func g_printf(s, x, y, limit = nil, align = nil, r = nil, sx = nil, sy = nil, ox = nil, oy = nil, kx = nil, ky = nil, last = nil):
    let f = g_getFont()
    if is_instance(x, Font):
        f = x
        x = y
        y = limit
        limit = align
        align = r
        r = sx
        sx = sy
        sy = ox
        ox = oy
        oy = kx
        kx = ky
        ky = last
    if is_instance(x, Transform):
        text_at(layout(f, s, y, limit ?? "left"), x, nil, nil, nil, nil, nil, nil, nil, nil)
    else:
        text_at(layout(f, s, limit, align ?? "left"), x, y, r, sx, sy, ox, oy, kx, ky)

func pixels_of(src):
    if type(src) == "string":
        let im = images.decode(files.bytes(src))
        return gfx.from_rgba(im.rgba, im.width, im.height)
    if is_instance(src, ImageData):
        return gfx.from_rgba(src.px.rgba(), src.px.width(), src.px.height())
    if is_instance(src, FileData):
        let im = images.decode(src.bytes)
        return gfx.from_rgba(im.rgba, im.width, im.height)
    fail("expected a file name or ImageData, not " .. type(src))
func g_newImage(src, settings = nil):
    return Texture(pixels_of(src), "Image")
func g_newCanvas(w = nil, h = nil, settings = nil):
    return Texture(gfx.canvas(to_int(w ?? screen.width()), to_int(h ?? screen.height())), "Canvas")
func g_setCanvas(c = nil, ...more):
    if type(c) == "array" or type(c) == "table":
        c = _love.list(c)
        c = c[0] if len(c) > 0 else nil
    canvas_of = c
    target = screen if c == nil else c.px
    sync()
func g_getCanvas():
    return canvas_of
func g_newQuad(x, y, w, h, sw, sh = nil):
    if is_instance(sw, Texture):
        return Quad(x, y, w, h, sw.w, sw.h)
    return Quad(x, y, w, h, sw, sh)

func g_newFont(...a):
    let size = 12
    let face = nil
    if len(a) > 0 and type(a[0]) == "string":
        if a[0].ends_with(".fnt"):
            let dir = a[0][:last_slash(a[0])]
            return bitmap_font(text_of(files.bytes(a[0])), name => pixels_of(dir .. name))
        face = ttf.parse(files.bytes(a[0]))
        size = a[1] if len(a) > 1 and type(a[1]) != "string" and a[1] != nil else 12
    elif len(a) > 0 and is_instance(a[0], FileData):
        face = ttf.parse(a[0].bytes)
        size = a[1] if len(a) > 1 and type(a[1]) != "string" and a[1] != nil else 12
    else:
        face = builtin_face()
        size = a[0] if len(a) > 0 and a[0] != nil else 12
    if size <= 0:
        fail("Invalid TrueType font size: " .. size)
    return Font(face, size)
func last_slash(s):
    let at = 0
    for i in range(len(s)):
        if s[i] == 47:
            at = i + 1
    return at
func g_newImageFont(src, chars, extra = 0):
    return image_font(pixels_of(src), chars, extra ?? 0)
func g_getFont():
    font ??= Font(builtin_face(), 12)
    return font
func g_setFont(f):
    font = f
func g_setNewFont(...a):
    font = g_newFont(...a)
    return font

func g_push(what = "transform"):
    if len(stack) >= 1024:
        fail("Maximum stack depth reached (more pushes than pops?)")
    stack.append([mat, [color, back, scissor, font, line_width, line_style, line_join, point_size, blend, canvas_of] if what == "all" else nil])
func g_pop():
    if len(stack) == 0:
        fail("Minimum stack depth reached (more pops than pushes?)")
    let [m, all] = stack.pop()
    mat = m
    if all == nil:
        use_matrix(m)
        return
    color = all[0]
    back = all[1]
    scissor = all[2]
    font = all[3]
    line_width = all[4]
    line_style = all[5]
    line_join = all[6]
    point_size = all[7]
    blend = all[8]
    g_setCanvas(all[9])
func g_origin():
    use_matrix([1.0, 0.0, 0.0, 1.0, 0.0, 0.0])
func g_translate(x, y):
    let m = mat
    use_matrix([m[0], m[1], m[2], m[3], m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]])
func g_scale(sx, sy = nil):
    let m = mat
    let t = sy ?? sx
    use_matrix([m[0] * sx, m[1] * sx, m[2] * t, m[3] * t, m[4], m[5]])
func g_rotate(r):
    let m = mat
    let c = mth.cos(r)
    let s = mth.sin(r)
    use_matrix([m[0] * c + m[2] * s, m[1] * c + m[3] * s, m[2] * c - m[0] * s, m[3] * c - m[1] * s, m[4], m[5]])
func g_shear(kx, ky):
    use_matrix(product(mat, [1.0, ky, kx, 1.0, 0.0, 0.0]))

func g_setScissor(x = nil, y = nil, w = nil, h = nil):
    if x == nil:
        scissor = nil
    else:
        if w < 0 or h < 0:
            fail("Can't set scissor with negative width and/or height.")
        scissor = [to_int(x), to_int(y), to_int(w), to_int(h)]
    apply_scissor()
func g_intersectScissor(x, y, w, h):
    if scissor == nil:
        g_setScissor(x, y, w, h)
        return
    let x0 = max2(scissor[0], x)
    let y0 = max2(scissor[1], y)
    g_setScissor(x0, y0, max2(0, min2(scissor[0] + scissor[2], x + w) - x0), max2(0, min2(scissor[1] + scissor[3], y + h) - y0))
func g_setBlendMode(m, a = nil):
    blend = [m, a ?? "alphamultiply"]
    apply_blend()
func g_setLineWidth(w):
    line_width = w
    apply_line()
func g_setLineStyle(s):
    line_style = s
    apply_line()
func g_setLineJoin(j):
    line_join = j
    apply_line()
func g_setPointSize(s):
    point_size = s
func g_reset():
    color = [1.0, 1.0, 1.0, 1.0]
    back = [0.0, 0.0, 0.0, 1.0]
    mat = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
    scissor = nil
    font = nil
    line_width = 1.0
    line_style = "smooth"
    line_join = "miter"
    point_size = 1.0
    blend = ["alpha", "alphamultiply"]
    g_setCanvas(nil)
func g_setDefaultFilter(min, mag = nil, aniso = 1):
    default_min = min
    default_mag = mag ?? min

func g_newMesh(a, b = "fan", c = nil, d = nil):
    let v = _love.list(a)
    if type(v) == "array" and len(v) > 0 and type(v[0]) == "array" and len(v[0]) > 0 and type(v[0][0]) == "string":      # a vertex format comes first
        return Mesh(b, c ?? "fan")
    return Mesh(v, b ?? "fan")
export const graphics = {
    setColor: g_setColor, getColor: g_getColor, setBackgroundColor: g_setBackgroundColor, getBackgroundColor: g_getBackgroundColor, clear: g_clear,
    rectangle: g_rectangle, circle: g_circle, ellipse: g_ellipse, arc: g_arc, line: g_line, polygon: g_polygon, points: g_points,
    draw: g_draw, print: g_print, printf: g_printf,
    newImage: g_newImage, newCanvas: g_newCanvas, setCanvas: g_setCanvas, getCanvas: g_getCanvas, newQuad: g_newQuad,
    newFont: g_newFont, newImageFont: g_newImageFont, getFont: g_getFont, setFont: g_setFont, setNewFont: g_setNewFont,
    newText: (f, s = nil) => Text(f, s),
    newSpriteBatch: (t, n = 1000, usage = nil) => SpriteBatch(t),
    newParticleSystem: (t, n = 1000) => ParticleSystem(t, n ?? 1000),
    newMesh: g_newMesh,
    push: g_push, pop: g_pop, origin: g_origin, translate: g_translate, scale: g_scale, rotate: g_rotate, shear: g_shear,
    applyTransform: t => use_matrix(product(mat, t.m)), replaceTransform: t => use_matrix(t.m),
    transformPoint: (x, y) => through(mat, x, y), inverseTransformPoint: (x, y) => through(inverted(mat), x, y),
    getStackDepth: () => len(stack),
    setScissor: g_setScissor, getScissor: () => scissor, intersectScissor: g_intersectScissor,
    setBlendMode: g_setBlendMode, getBlendMode: () => blend,
    setLineWidth: g_setLineWidth, getLineWidth: () => line_width, setLineStyle: g_setLineStyle, getLineStyle: () => line_style,
    setLineJoin: g_setLineJoin, getLineJoin: () => line_join, setPointSize: g_setPointSize, getPointSize: () => point_size,
    setDefaultFilter: g_setDefaultFilter, getDefaultFilter: () => [default_min, default_mag, 1],
    getWidth: () => screen.width(), getHeight: () => screen.height(), getDimensions: () => [screen.width(), screen.height()],
    getPixelWidth: () => screen.width(), getPixelHeight: () => screen.height(), getPixelDimensions: () => [screen.width(), screen.height()],
    getDPIScale: () => 1.0, isActive: () => true, isGammaCorrect: () => false, isCreated: () => true,
    reset: g_reset, present: () => nil, flushBatch: () => nil, discard: (...a) => nil,
    setWireframe: on => nil, isWireframe: () => false, setColorMask: (...a) => nil, getColorMask: () => color_mask,
    getRendererInfo: () => ["Sprint", "1.0", "Sprint", "software"],
    getSupported: () => ({canvas: true, npot: true, shader: false}),
    getSystemLimits: () => ({texturesize: 16384, multicanvas: 1, canvasmsaa: 0, pointsize: 1024}),
    getStats: () => ({drawcalls: 0, canvasswitches: 0, texturememory: 0, images: 0, canvases: 0, fonts: 0, shaderswitches: 0, drawcallsbatched: 0}),
    newShader: (...a) => unsupported("love.graphics.newShader"), setShader: (s = nil) => nil if s == nil else unsupported("love.graphics.setShader"), getShader: () => nil,
    stencil: (...a) => unsupported("love.graphics.stencil"), setStencilTest: (...a) => nil if len(a) == 0 or a[0] == nil else unsupported("love.graphics.setStencilTest"),
    captureScreenshot: how => pending_shots.append(how)}
