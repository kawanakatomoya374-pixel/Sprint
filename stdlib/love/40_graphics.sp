# ---- love.graphics ----------------------------------------------------------
func color4(r, g = nil, b = nil, a = nil):
    if g == nil:
        r = _love.list(r)
        return [r[0], r[1], r[2], (r[3] if len(r) > 3 else nil) ?? 1.0]
    return [r, g, b, a ?? 1.0]
func use_matrix(m):
    let deep = len(m) != 6
    if deep != (len(mat) != 6):
        mat = m
        retarget()
    else:
        mat = m
        send_matrix()
func send_matrix():
    let m = mat
    if len(m) == 6:
        _love.place(target, m)
    else:
        target.set_matrix(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15])
# bring a render target to the current state
func sync():
    target.set_color(color[0], color[1], color[2], color[3])
    send_matrix()
    apply_blend()
    apply_line()
    apply_scissor()
func masked():
    return not (color_mask[0] and color_mask[1] and color_mask[2] and color_mask[3])
# choose what draws from now on: the canvas itself, or the renderer when the state needs it
func retarget():
    let need = gpu > 0 or shader != nil or stencil_act > 0 or stencil_cmp != "always" or depth_cmp != "always" or depth_write or wire or masked() or len(mat) != 6
    if need or plain_target == nil and (len(rts) > 0 or rts_ds != nil):
        go_rich()
    else:
        rich = false
        target = plain_target ?? screen
        if target != nil:
            sync()
func raster_state(c):
    rend.set_raster((1 if color_mask[0] else 0) | (2 if color_mask[1] else 0) | (4 if color_mask[2] else 0) | (8 if color_mask[3] else 0), 0 if c == "none" else 1 if c == "back" else 2, winding == "cw", wire)
func depth_buffer(w, h):
    let key = f"{w} {h} {len(rts) == 0}"
    let b = depth_buffers[key]
    if b == nil:
        b = _gl.tex(0, "depth24stencil8", w, h, 1, 1)
        depth_buffers[key] = b
    return b
func go_rich():
    rend ??= _gl.renderer()
    let w = [r for r in rts]
    let ds = nil
    if rts_ds != nil:
        ds = [rts_ds[0].px, rts_ds[1], rts_ds[2]]
    elif len(rts) == 0:
        if stencil_act > 0 or stencil_cmp != "always" or depth_cmp != "always" or depth_write or f"{screen.width()} {screen.height()} true" in depth_buffers:
            ds = [depth_buffer(screen.width(), screen.height()), 0, 0]
    elif rts_flags != 0:
        let [t, z, m] = rts[0]
        ds = [depth_buffer(max2(t.pw >> m, 1), max2(t.ph >> m, 1)), 0, 0]
    let on_screen = len(rts) == 0 and rts_ds == nil
    rend.target([[screen, 0, 0]] if on_screen else [[r[0].px, r[1], r[2]] for r in rts], ds[0] if ds != nil else nil, ds[1] if ds != nil else 0, ds[2] if ds != nil else 0, on_screen)
    if stencil_act > 0:
        rend.set_stencil(7, stencil_val, stencil_act)
    else:
        rend.set_stencil(COMPARES.index_of(stencil_cmp) + 1, stencil_ref, 0)
    rend.set_depth(COMPARES.index_of(depth_cmp) + 1, depth_write)
    raster_state("none")
    rend.set_shader(shader.sh if shader != nil else nil)
    target = rend
    rich = true
    sync()
func apply_line():
    target.set_line(line_width, 0 if line_join == "none" else 1 if line_join == "bevel" else 2, line_style == "smooth")
func apply_scissor():
    if scissor == nil:
        target.clear_clip()
    else:
        target.set_clip(scissor[0], scissor[1], scissor[2], scissor[3])
func apply_blend():
    target.set_blend(blend_name)
const BLENDS = ["alpha", "add", "subtract", "multiply", "lighten", "darken", "screen", "replace", "none"]
let BLEND_OF = {"alphamultiply": {}, "premultiplied": {}}      # what name_blend gave, and the pair of names
func name_blend(m, a):
    one_of("blend mode", m, BLENDS)
    one_of("blend alpha mode", a, ["alphamultiply", "premultiplied"])
    let pm = a == "premultiplied"
    if m in ["multiply", "lighten", "darken"] and not pm:
        fail(f"The '{m}' blend mode must be used with premultiplied alpha.")
    match m:
        case "alpha" | "add" | "subtract" | "replace":
            return m .. "_pm" if pm else m
        case "screen":
            return "screen" if pm else "screen_am"
        case "none":
            return "replace_pm"
        case _:
            return m
# run f with the coordinate system moved as the arguments of draw() say
func g_setColor(r, g = nil, b = nil, a = nil):
    if b == nil:
        color = _love.tint(target, r, g, b, a)
        return
    a ??= 1.0
    color = [r, g, b, a]
    target.set_color(r, g, b, a)
func g_getColor():
    return _love.shade(color)
func g_setBackgroundColor(r, g = nil, b = nil, a = nil):
    back = color4(r, g, b, a)
func g_getBackgroundColor():
    return f32(back)
func g_clear(...a):
    let n = len(a)
    let st = 0
    let dp = 1.0
    let from_ = -1
    let colors = nil
    let one = [0.0, 0.0, 0.0, 0.0]
    if n > 0 and (type(a[0]) == "table" or type(a[0]) == "array"):
        colors = []
        for i in range(n):
            let v = a[i]
            if type(v) == "table" or type(v) == "array":
                v = _love.list(v)
                colors.append(color4(v[0], v[1], v[2], v[3] if len(v) > 3 else nil) if len(v) > 0 else nil)
            elif v == nil:
                colors.append(nil)
            else:
                from_ = i
                break
        if len(colors) == 1:
            one = colors[0]
            colors = nil
    elif n > 0 and type(a[0]) == "bool":
        one = one if a[0] else nil
        from_ = 1
    elif n > 0 and a[0] != nil:
        one = color4(a[0], a[1] if n > 1 else nil, a[2] if n > 2 else nil, a[3] if n > 3 else nil)
        from_ = 4
    if from_ >= 0:
        let v = a[from_] if from_ < n else nil
        st = nil if v == false else v if type(v) != "bool" and v != nil else 0
        v = a[from_ + 1] if from_ + 1 < n else nil
        dp = nil if v == false else v if type(v) != "bool" and v != nil else 1.0
    clear_all(one, colors, st, dp)
func clear_all(one, colors, st, dp):
    let buffers = rts_ds != nil or rts_flags != 0 or len(rts) == 0 and f"{screen.width()} {screen.height()} true" in depth_buffers
    if not rich and not buffers and colors == nil:
        if one != nil:
            target.clear_rgba(one[0], one[1], one[2], one[3])
        return
    func f():
        if colors != nil:
            for i in range(len(colors)):
                if colors[i] != nil and i < len(rts):
                    target.clear(i, colors[i], nil, nil)
            target.clear(0, nil, st, dp)
        else:
            target.clear(-1, one, st, dp)
    with_rich(f)
func end_stencil():
    stencil_act = 0
    retarget()
func g_stencil(f, action = nil, value = nil, keep = nil):
    if type(f) != "function":
        fail(f"bad argument #1 to 'stencil' (function expected, got {got(f)})")
    let act = ["replace", "increment", "decrement", "incrementwrap", "decrementwrap", "invert"]
    one_of("stencil draw action", action ?? "replace", act)
    if len(rts) > 0 or rts_ds != nil:
        if rts_flags & 2 == 0 and (rts_ds == nil or rts_ds[0].fmt not in ["stencil8", "depth24stencil8", "depth32fstencil8"]):
            fail("Drawing to the stencil buffer with a Canvas active requires either stencil=true or a custom stencil-type Canvas to be used, in setCanvas.")
    else:
        depth_buffer(screen.width(), screen.height())
    if keep == nil or keep == false:
        clear_all(nil, nil, 0, nil)
    elif keep != true:
        clear_all(nil, nil, to_int(keep), nil)
    stencil_act = act.index_of(action ?? "replace") + 1
    stencil_val = to_int(value ?? 1)
    retarget()
    defer end_stencil()
    f()
func g_setStencilTest(c = nil, v = nil):
    if c == nil:
        c = "always"
        v = 0
    one_of("compare mode", c, COMPARES)
    if type(v) != "int" and type(v) != "float":
        fail(f"bad argument #2 to 'setStencilTest' (number expected, got {got(v)})")
    stencil_cmp = c
    stencil_ref = to_int(v)
    retarget()
func g_setDepthMode(c = nil, w = nil):
    if c == nil and w == nil:
        c = "always"
        w = false
    one_of("compare mode", c, COMPARES)
    if type(w) != "bool":
        fail(f"bad argument #2 to 'setDepthMode' (boolean expected, got {got(w)})")
    depth_cmp = c
    depth_write = w
    if c != "always" or w:
        want_gpu()
    retarget()
func g_setColorMask(...a):
    color_mask = [true, true, true, true] if len(a) == 0 or len(a) == 1 and a[0] == nil else [a[i] == true for i in range(4)]
    retarget()
func g_setWireframe(on = nil):
    if type(on) != "bool":
        fail(f"bad argument #1 to 'setWireframe' (boolean expected, got {got(on)})")
    wire = on
    retarget()
func g_setCull(m):
    cull = one_of("cull mode", m, ["none", "back", "front"])
func g_setWinding(m):
    winding = one_of("vertex winding", m, ["cw", "ccw"])
    if rich:
        raster_state("none")
func g_setShader(s = nil):
    if s != nil and not is_instance(s, Shader):
        fail(f"bad argument #1 to 'setShader' (Shader expected, got {got(s)})")
    if s != shader:
        calls["shaderswitches"] += 1
    shader = s
    if rich and gpu > 0:
        rend.set_shader(s.sh if s != nil else nil)      # the rest is as it was
    else:
        retarget()
func g_validateShader(gles, a, b = nil):
    try:
        compiled(a, b)
        return true
    catch e:
        return [false, e.message]
func filled(mode):
    if mode == "fill":
        return true
    if mode != "line":
        fail("Invalid draw mode: " .. to_string(mode))
    return false

func g_rectangle(mode, x, y, w, h, rx = nil, ry = nil, seg = nil):
    if rich and seg != nil:
        target.shape(filled(mode), 0, x, y, w, h, rx ?? 0, ry ?? rx ?? 0, seg)
    else:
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
    if rich:
        target.shape(filled(mode), 1, x, y, rx, ry, 0, 0, seg)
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
    if rich and len(a) > 5 and a[5] != nil:
        target.shape(filled(mode), 2, a[0], a[1], a[2], a[3], a[4], form, a[5])
    else:
        target.shape(filled(mode), 2, a[0], a[1], a[2], a[3], a[4], form)
func g_line(...p):
    target.poly(false, flat(p), false)
func g_polygon(mode, ...p):
    target.poly(filled(mode), flat(p), true)
func g_points(...p):
    let q = flat(p)
    if len(q) > 0 and type(q[0]) == "array":      # {{x, y, r, g, b, a}, ...}
        let c = _love.shade(color)
        for v in q:
            if len(v) > 2:
                target.set_color(v[2] * c[0], v[3] * c[1], v[4] * c[2], (v[5] if len(v) > 5 else 1.0) * c[3])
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
        let px = d.px
        if shader != nil or len(rts) > 0 or not d.readable or d.dim != "2d":
            px = paintable(d)
        if rich or d.fancy or q != nil and (q.sw != d.pw or q.sh != d.ph or q.x < 0 or q.y < 0 or q.x + q.w > q.sw or q.y + q.h > q.sh):
            let z = q.layer if q != nil else 0
            if d.dim == "array" and (z < 0 or z >= d.layers):
                fail(f"Invalid layer: {z + 1} (Texture has {d.layers} layers)")
            if rich:
                place_rich(px, d, q, z, a, b, r, sx, sy, ox, oy, kx, ky)
            else:
                once_rich(px, d, q, z, a, b, r, sx, sy, ox, oy, kx, ky)
        elif q != nil:
            target.image(px, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, q.x, q.y, q.w, q.h)
        else:
            target.image(px, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, 0, 0, d.w, d.h)
        return
    if q != nil:
        fail("Drawable is not a texture")
    if d == nil:
        fail("bad argument #1 to 'draw' (Drawable expected, got nil)")
    let old = mat
    use_matrix(placed(old, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0))
    d.paint(target)
    use_matrix(old)

# apart from g_draw: a closure there would make every draw keep its arguments in cells
func once_rich(px, d, q, z, a, b, r, sx, sy, ox, oy, kx, ky):
    with_rich(() => place_rich(px, d, q, z, a, b, r, sx, sy, ox, oy, kx, ky))
func place_rich(px, d, q, z, a, b, r, sx, sy, ox, oy, kx, ky):
    if q != nil:
        target.image(px, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, q.x, q.y, q.w, q.h, q.sw, q.sh, z)
    else:
        target.image(px, a ?? 0, b ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0, 0, 0, d.w, d.h, d.w, d.h, z)
func g_drawLayer(d, layer, a = nil, ...more):
    if not is_instance(d, Texture):
        fail("bad argument #1 to 'drawLayer' (Texture expected)")
    if d.dim != "array":
        fail("drawLayer can only be used with Array Textures!")
    let q = Quad(0, 0, d.w, d.h, d.w, d.h)
    if is_instance(a, Quad):
        q = Quad(a.x, a.y, a.w, a.h, a.sw, a.sh)
        a = more[0] if len(more) > 0 else nil
        more = more[1:]
    q.layer = to_int(layer) - 1
    if is_instance(a, Transform):
        let old = mat
        use_matrix(product(old, a.m))
        g_draw(d, q)
        use_matrix(old)
    else:
        g_draw(d, q, a, ...more)
func g_drawInstanced(m, n, x = nil, y = nil, r = nil, sx = nil, sy = nil, ox = nil, oy = nil, kx = nil, ky = nil):
    if not is_instance(m, Mesh):
        fail("bad argument #1 to 'drawInstanced' (Mesh expected)")
    if is_instance(x, Transform):
        let old = mat
        use_matrix(product(old, x.m))
        m.paint(target, n)
        use_matrix(old)
    else:
        let old = mat
        use_matrix(placed(old, x ?? 0, y ?? 0, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0))
        m.paint(target, n)
        use_matrix(old)

func text_at(run, x, y, r, sx, sy, ox, oy, kx, ky):
    if is_instance(x, Transform):
        let old = mat
        use_matrix(product(old, x.m))
        run.draw(target)
        use_matrix(old)
        return
    x ??= 0
    y ??= 0
    if r == nil and sx == nil and ox == nil and oy == nil and kx == nil and ky == nil and len(mat) == 6:
        # moved only: the matrix with another origin
        _love.turn(target, mat, 0, x, y)
        run.draw(target)
        _love.place(target, mat)
        return
    let old = mat
    use_matrix(placed(old, x, y, r ?? 0, sx ?? 1, sy ?? sx ?? 1, ox ?? 0, oy ?? 0, kx ?? 0, ky ?? 0))
    run.draw(target)
    use_matrix(old)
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
    if type(s) != "string":
        need_text(s, "print")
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
    need_text(s, "printf")
    let k = 3 if is_instance(x, Transform) else 4
    need_number(y if k == 3 else limit, k, "printf")
    one_of("alignment", (limit if k == 3 else align) ?? "left", ALIGNS)
    if is_instance(x, Transform):
        text_at(layout(f, s, y, limit ?? "left"), x, nil, nil, nil, nil, nil, nil, nil, nil)
    else:
        text_at(layout(f, s, limit, align ?? "left"), x, y, r, sx, sy, ox, oy, kx, ky)

func pixels_of(src):
    let d = image_data(src)
    return d.clone().px if d == src else d.px
# the pixels behind a file name, a File, FileData or ImageData
func image_data(src, plain = false):
    if is_instance(src, ImageData) or is_instance(src, CompressedImageData):
        return src
    if type(src) == "string":
        return decode_image(files.bytes(src), src, plain)
    if is_instance(src, FileData):
        return decode_image(src.bytes_(), src.getFilename(), plain)
    if is_instance(src, Data):
        return decode_image(_ldata.bytes(src.bytes_()), nil, plain)
    if is_instance(src, File):
        return decode_image(files.bytes(src.getFilename()), src.getFilename(), plain)
    fail("bad argument #1 (ImageData expected, got " .. got(src) .. ")")
func decode_image(b, name, plain):
    if not plain and is_compressed_file(b):
        return CompressedImageData(b)
    let d = other_picture(b)
    if d != nil:
        let o = ImageData(pixel_store(d[0], d[1], d[2]), d[0])
        _gl.fill(o.px, 0, 0, d[0], d[3])
        return o
    let im = nil
    try:
        im = images.decode(b)
    catch e:
        fail(f"Could not decode file '{name}' to ImageData: unsupported file format" if name != nil else "Could not decode data to ImageData: unsupported encoded format")
    if images.format(b) == "png" and im.deep != nil:
        let o = ImageData(pixel_store("rgba16", im.width, im.height), "rgba16")
        _gl.fill(o.px, 0, 0, "rgba16", im.deep)
        return o
    return ImageData(gfx.from_rgba(im.rgba, im.width, im.height))
func full_levels(w, h, d = 1):
    let n = 1
    let m = max2(max2(w, h), d)
    while m > 1:
        m = m // 2
        n += 1
    return n
func at_scale(src):
    let name = src if type(src) == "string" else src.name if is_instance(src, FileData) else ""
    if "@" not in name:
        return 1.0
    # "picture@2x.png"
    let last = name.split("@")[-1]
    let dot = last.find(".")
    last = last[0:dot] if dot >= 0 else last
    let n = 0
    while n < len(last) and last[n] >= 48 and last[n] <= 57:
        n += 1
    return to_float(last[0:n]) if n > 0 and n < 9 and last.lower().ends_with("x") and to_float(last[0:n]) > 0 else 1.0
# slices: [slice][mipmap] (volumes: [mipmap][slice]), each of ImageData or CompressedImageData
func build_image(dim, slices, set, src):
    if set != nil:
        for k, v in set:
            if k not in ["mipmaps", "linear", "dpiscale"]:
                fail(f"Invalid image setting name: {k}")
    let scale = to_float(option(set, "dpiscale") ?? at_scale(src))
    let volume = dim == "volume"
    if len(slices) == 0 or len(slices[0]) == 0:
        fail("At least one ImageData or CompressedImageData is required!")
    let count = len(slices[0]) if volume else len(slices)
    let given = len(slices) if volume else len(slices[0])
    let get = (z, m) => slices[m][z] if volume else slices[z][m]
    if dim == "cube" and count != 6:
        fail("Cube textures must have exactly 6 sides.")
    let first = get(0, 0)
    let compressed = is_instance(first, CompressedImageData)
    let w = first.getWidth()
    let h = first.getHeight()
    if compressed and given == 1 and len(first.mips) > 1 and option(set, "mipmaps") == true:
        given = len(first.mips)
        slices = [s[0].each_level() for s in slices] if not volume else [[s.each_level()[m] for s in slices[0]] for m in range(given)]
    let all = full_levels(w, h, count if volume else 1)
    if given != all and given != 1:
        fail(f"Image does not have all required mipmap levels (expected {all}, got {given})")
    if dim == "cube" and w != h:
        fail("Cube images must have equal widths and heights for each cube face.")
    let mipmode = "data" if given > 1 else "generated" if option(set, "mipmaps") == true and not compressed else "none"
    let fmt = first.fmt
    if dim == "2d" and mipmode == "none" and fmt == "rgba8":
        let t = Texture(first.clone().px if not compressed else first.pixels(), "Image", "2d", "rgba8", scale)
        t.is_compressed = compressed
        t.given_format = first.format if compressed else nil
        return t
    let px = _gl.tex(DIM_NO[dim], fmt, w, h, count, all if mipmode != "none" else 1)
    for m in range(given):
        let mw = max2(w >> m, 1)
        let mh = max2(h >> m, 1)
        for z in range(max2(count >> m, 1) if volume else count):
            if not volume and len(slices[z]) != given:
                fail("All Image layers must have the same mipmap count.")
            if volume and len(slices[m]) != max2(count >> m, 1):
                fail(f"Invalid number of image data layers in mipmap level {m + 1} (expected {max2(count >> m, 1)}, got {len(slices[m])})")
            let d = get(z, m)
            if d.getWidth() != mw:
                fail(f"Width of image data (slice {z + 1}, mipmap level {m + 1}) is incorrect (expected {mw}, got {d.getWidth()})")
            if d.getHeight() != mh:
                fail(f"Height of image data (slice {z + 1}, mipmap level {m + 1}) is incorrect (expected {mh}, got {d.getHeight()})")
            if is_instance(d, CompressedImageData) != compressed or d.fmt != fmt or compressed and d.format != first.format:
                fail("All Image slices and mipmaps must have the same pixel format.")
            _gl.copy(px, z, m, 0, 0, d.pixels() if compressed else d.px, 0, 0, 0, 0, mw, mh)
    if mipmode == "generated":
        px.mipmaps()
    let t = Texture(px, "Image", dim, fmt, scale, count, mipmode)
    t.is_compressed = compressed
    t.given_format = first.format if compressed else nil
    return t
func is_list(v):
    return type(v) == "array" or type(v) == "table"
func g_newImage(src, settings = nil):
    if is_list(src):
        let l = _love.list(src)
        return build_image("2d", [[image_data(v) for v in l]], settings, l[0])
    return build_image("2d", [[image_data(src)]], settings, src)
func g_newArrayImage(src, settings = nil):
    if not is_list(src):
        let d = image_data(src)
        return build_image("array", [[s] for s in d.slices()] if is_instance(d, CompressedImageData) else [[d]], settings, src)
    let l = _love.list(src)
    if is_list(l[0]):
        return build_image("array", [[image_data(v) for v in _love.list(s)] for s in l], settings, _love.list(l[0])[0])
    return build_image("array", [[image_data(v)] for v in l], settings, l[0])
func g_newCubeImage(src, settings = nil):
    if not is_list(src):
        let d = image_data(src)
        return build_image("cube", [[s] for s in d.slices()] if is_instance(d, CompressedImageData) else [[f] for f in cube_faces(d)], settings, src)
    let l = _love.list(src)
    if is_list(l[0]):
        if len(l) != 6:
            fail("Cubemap images must have 6 faces.")
        return build_image("cube", [[image_data(v) for v in _love.list(s)] for s in l], settings, _love.list(l[0])[0])
    let d = [image_data(v) for v in l]
    if len(d) > 0 and is_instance(d[0], ImageData) and d[0].getWidth() != d[0].getHeight():
        let levels = [cube_faces(v) for v in d]
        return build_image("cube", [[levels[m][z] for m in range(len(d))] for z in range(6)], settings, l[0])
    return build_image("cube", [[v] for v in d], settings, l[0])
func g_newVolumeImage(src, settings = nil):
    if not is_list(src):
        let d = image_data(src)
        return build_image("volume", [d.slices()] if is_instance(d, CompressedImageData) else [volume_layers(d)], settings, src)
    let l = _love.list(src)
    if is_list(l[0]):
        return build_image("volume", [[image_data(v) for v in _love.list(s)] for s in l], settings, _love.list(l[0])[0])
    return build_image("volume", [[image_data(v) for v in l]], settings, l[0])
func cut_out(d, x, y, w, h):
    let o = ImageData(pixel_store(d.fmt, w, h), d.fmt)
    o.paste(d, 0, 0, x, y, w, h)
    return o
export func cube_faces(d):
    let [tw, th] = d.getDimensions()
    let s = 0
    let at = nil
    if tw % 3 == 0 and th % 4 == 0 and tw // 3 == th // 4:
        s = tw // 3
        at = [[1, 1], [1, 3], [1, 0], [1, 2], [0, 1], [2, 1]]
    elif tw % 4 == 0 and th % 3 == 0 and tw // 4 == th // 3:
        s = tw // 4
        at = [[2, 1], [0, 1], [1, 0], [1, 2], [1, 1], [3, 1]]
    elif th % 6 == 0 and tw == th // 6:
        s = tw
        at = [[0, i] for i in range(6)]
    elif tw % 6 == 0 and tw // 6 == th:
        s = th
        at = [[i, 0] for i in range(6)]
    else:
        fail("Unknown cubemap image dimensions!")
    return [cut_out(d, p[0] * s, p[1] * s, s, s) for p in at]
func volume_layers(d):
    let [w, h] = d.getDimensions()
    if w % h == 0:
        return [cut_out(d, i * h, 0, h, h) for i in range(w // h)]
    if h % w != 0:
        fail("Cannot extract volume layers from source ImageData.")
    return [cut_out(d, 0, i * w, w, w) for i in range(h // w)]

func g_newCanvas(w = nil, h = nil, layers = nil, settings = nil):
    if is_list(layers):
        settings = layers
        layers = nil
    let dim = "2d" if layers == nil else "array"
    let fmt = "normal"
    let mipmode = "none"
    let readable = nil
    let scale = 1.0
    let msaa = 0
    if settings != nil:
        for k, v in settings:
            match k:
                case "type":
                    dim = one_of("texture type", v, DIMS)
                case "format":
                    fmt = v
                case "readable":
                    readable = v
                case "msaa":
                    msaa = v
                case "dpiscale":
                    scale = to_float(v)
                case "mipmaps":
                    mipmode = one_of("Canvas mipmap mode", v, ["none", "manual", "auto"])
                case _:
                    fail(f"Invalid canvas setting name: {k}")
    if fmt not in COLOR_FORMATS and fmt not in DEPTH_FORMATS and fmt not in ["normal", "hdr"]:
        fail(f"Invalid pixel format: {fmt}")
    fmt = "rgba8" if fmt == "normal" else "rgba16f" if fmt == "hdr" else fmt
    let deep = fmt in DEPTH_FORMATS
    readable ??= not deep
    let pw = to_int((w ?? screen.width()) * scale + 0.5) if scale != 1.0 else to_int(w ?? screen.width())
    let ph = to_int((h ?? screen.height()) * scale + 0.5) if scale != 1.0 else to_int(h ?? screen.height())
    if pw <= 0 or ph <= 0:
        fail("Canvas dimensions must be greater than 0.")
    if dim != "2d" and dim != "cube" and (layers ?? 1) <= 0:
        fail("Canvas dimensions must be greater than 0.")
    if (not readable or msaa > 1) and mipmode != "none":
        fail("Non-readable and MSAA textures cannot have mipmaps.")
    if mipmode == "auto" and deep:
        fail("Automatic mipmap generation cannot be used for depth/stencil Canvases.")
    if fmt == "la8" or fmt == "stencil8" and readable:
        fail(f"The {fmt}{' readable' if readable == deep else ''} canvas format is not supported by your graphics drivers.")
    if msaa > 1 and dim != "2d":
        fail("MSAA is only supported for 2D texture types.")
    if not readable and dim != "2d":
        fail("Non-readable pixel formats are only supported for 2D texture types.")
    if dim == "cube" and pw != ph:
        fail("Cubemap textures must have equal width and height.")
    if max2(pw, ph) > 16384:
        fail(f"Cannot create texture: {'pixel width' if pw > ph else 'pixel height'} of {max2(pw, ph)} is too large for this system.")
    let px = nil
    if dim == "2d" and fmt == "rgba8" and mipmode == "none":
        px = gfx.canvas(pw, ph)
    else:
        px = _gl.tex(DIM_NO[dim], fmt, pw, ph, 6 if dim == "cube" else layers ?? 1, full_levels(pw, ph, layers ?? 1 if dim == "volume" else 1) if mipmode != "none" else 1)
    let t = Texture(px, "Canvas", dim, fmt, scale, layers ?? 1, mipmode)
    t.readable = readable
    t.samples = _gl.samples(px, msaa) if msaa > 1 else 0
    return t
func is_active(t, slice):
    for r in rts:
        if r[0] == t and (slice == nil or r[1] == slice):
            return true
    return rts_ds != nil and rts_ds[0] == t
# {canvas, layer = / face =, mipmap = }
func target_spec(v):
    let c = v[1] if type(v) == "table" and lua_mode else v[0] ?? v[1]
    if not is_instance(c, Texture) or c.kind != "Canvas":
        fail("bad argument #1 to 'setCanvas' (Canvas expected)")
    let z = 0
    if c.dim != "2d":
        let name = "face" if c.dim == "cube" else "layer"
        z = to_int((option(v, name) if type(v) == "table" else v[1]) ?? fail(f"expected number field '{name}' in table")) - 1
    return [c, z, to_int((option(v, "mipmap") if type(v) == "table" else v[2] if len(v) > 2 else nil) ?? 1) - 1]
# what a list holds, each as it is (a table's fields with names stay with it)
func items(c):
    if type(c) == "array":
        return c
    let out = []
    while c[len(out) + 1] != nil:
        out.append(c[len(out) + 1])
    return out
func g_setCanvas(c = nil, ...more):
    if stencil_act > 0:
        stencil_act = 0
    if c == nil:
        set_targets([], nil, 0)
        return
    if len(more) == 0 and is_instance(c, Texture) and c.kind == "Canvas" and c.dim == "2d" and c.fmt not in DEPTH_FORMATS:
        set_targets([[c, 0, 0]], nil, 0)
        return
    let list = []
    let ds = nil
    let flags_ = 0
    if is_list(c):
        for v in items(c):
            if is_list(v):
                list.append(target_spec(v))
            else:
                if v.dim != "2d":
                    fail("Non-2D canvases must use the table-of-tables variant of setCanvas.")
                list.append([v, 0, 0])
        if type(c) == "table":
            let d = c["depthstencil"]
            if is_list(d):
                ds = target_spec(d)
            elif d == true:
                flags_ = 3
            elif d != nil and d != false:
                ds = [d, 0, 0]
            if ds == nil:
                flags_ |= (1 if c["depth"] == true else 0) | (2 if c["stencil"] == true else 0)
    else:
        let a = [c] + more
        let i = 0
        while i < len(a) and a[i] != nil:
            let t = a[i]
            if not is_instance(t, Texture) or t.kind != "Canvas":
                fail(f"bad argument #{i + 1} to 'setCanvas' (Canvas expected, got {got(t)})")
            let num = a[i + 1] if i + 1 < len(a) else nil
            if i == 0 and t.dim != "2d":
                list.append([t, to_int(num ?? fail("bad argument #2 to 'setCanvas' (number expected, got no value)")) - 1, to_int((a[i + 2] if i + 2 < len(a) else nil) ?? 1) - 1])
                break
            if t.dim != "2d":
                fail("This variant of setCanvas only supports 2D texture types.")
            if type(num) == "int" or type(num) == "float":
                list.append([t, 0, to_int(num) - 1])
                i += 1
            else:
                list.append([t, 0, 0])
            i += 1
    if len(list) == 0 and ds == nil:
        set_targets([], nil, 0)
        return
    if len(list) > 8:
        fail(f"This system can't simultaneously render to {len(list)} canvases.")
    let pw = nil
    let ph = nil
    for r in list + ([ds] if ds != nil else []):
        let [t, z, m] = r
        let deep = t.fmt in DEPTH_FORMATS
        if deep != (r == ds):
            fail("Only depth/stencil format Canvases can be used with the 'depthstencil' field of the table passed into setCanvas." if r == ds else "Depth/stencil format Canvases must be used with the 'depthstencil' field of the table passed into setCanvas.")
        if m < 0 or m >= t.mips:
            fail(f"Invalid mipmap level {m + 1}.")
        if not t.slice_ok(z):
            fail(f"Invalid slice index: {z + 1}.")
        pw ??= max2(t.pw >> m, 1)
        ph ??= max2(t.ph >> m, 1)
        if max2(t.pw >> m, 1) != pw or max2(t.ph >> m, 1) != ph:
            fail("All canvases must have the same pixel dimensions.")
    set_targets(list, ds, flags_)
func set_targets(list, ds, flags_):
    for r in rts:      # automatic mipmaps of what was drawn on
        if r[0].mipmode == "auto" and r[2] == 0:
            r[0].px.mipmaps()
    if len(list) > 0 or len(rts) > 0:
        calls["canvasswitches"] += 1
    rts = list
    rts_ds = ds
    rts_flags = flags_
    canvas_of = list[0][0] if len(list) > 0 else nil
    plain_target = list[0][0].px if len(list) == 1 and ds == nil and not list[0][0].px_is_tex() else nil
    retarget()
func g_getCanvas():
    if len(rts) == 0:
        return nil
    let tables = rts_ds != nil
    for r in rts:
        tables = tables or r[2] != 0 or r[0].dim != "2d"
    if not tables:
        return rts[0][0] if len(rts) == 1 else [r[0] for r in rts]
    func one(r):
        let t = {}
        t[1] = r[0]
        if r[0].dim != "2d":
            t["face" if r[0].dim == "cube" else "layer"] = r[1] + 1
        t["mipmap"] = r[2] + 1
        return t
    let out = {}
    for i in range(len(rts)):
        out[i + 1] = one(rts[i])
    if rts_ds != nil:
        out["depthstencil"] = one(rts_ds)
    return out
func g_newQuad(x, y, w, h, sw, sh = nil):
    if is_instance(sw, Texture):
        return Quad(x, y, w, h, sw.w, sw.h)
    return Quad(x, y, w, h, sw, sh)

func g_newFont(...a):
    return Font(a[0] if len(a) > 0 and is_instance(a[0], Rasterizer) else f_newRasterizer(...a))
func g_newImageFont(...a):
    if len(a) > 0 and is_instance(a[0], Rasterizer):
        return Font(a[0])
    need_type(a[1] if len(a) > 1 else nil, "string", 2, "newImageFont")
    return Font(f_newImageRasterizer(...a))
func g_getFont():
    pen_font ??= Font(f_newTrueTypeRasterizer(12))
    return pen_font
func g_setFont(f):
    if not is_instance(f, Font):
        fail(f"bad argument #1 to 'setFont' (Font expected, got {got(f)})")
    pen_font = f
func g_setNewFont(...a):
    pen_font = g_newFont(...a)
    return pen_font

func g_newText(f, s = nil):
    if not is_instance(f, Font):
        fail(f"bad argument #1 to 'newText' (Font expected, got {got(f)})")
    if s != nil:
        need_text(s, "newText")
    return Text(f, s)

func g_push(what = "transform"):
    if len(stack) >= 1024:
        fail("Maximum stack depth reached (more pushes than pops?)")
    if what == "all":
        push_all()
    else:
        stack.append(mat)                # (six or sixteen numbers; push_all has two elements)
func push_all():
    stack.append([mat, [color, back, scissor, pen_font, line_width, line_style, line_join, point_size, blend, [rts, rts_ds, rts_flags], shader, stencil_cmp, stencil_ref, depth_cmp, depth_write, cull, winding, wire, color_mask, blend_name]])
func g_pop():
    if len(stack) == 0:
        fail("Minimum stack depth reached (more pops than pushes?)")
    let m = stack.pop()
    if len(m) == 2:
        pop_all(m[0], m[1])
    elif len(m) == 6 and len(mat) == 6:
        mat = m
        _love.place(target, m)
    else:
        use_matrix(m)
func pop_all(m, all):
    mat = m
    color = all[0]
    back = all[1]
    scissor = all[2]
    pen_font = all[3]
    line_width = all[4]
    line_style = all[5]
    line_join = all[6]
    point_size = all[7]
    blend = all[8]
    shader = all[10]
    stencil_cmp = all[11]
    stencil_ref = all[12]
    depth_cmp = all[13]
    depth_write = all[14]
    cull = all[15]
    winding = all[16]
    wire = all[17]
    color_mask = all[18]
    blend_name = all[19]
    let [a, b, c] = all[9]
    if a == rts and b == rts_ds and c == rts_flags:
        retarget()
    else:
        set_targets(a, b, c)
func g_origin():
    if len(mat) == 6:
        mat = UPRIGHT
        _love.place(target, UPRIGHT)
    else:
        use_matrix(UPRIGHT)
func g_translate(x, y):
    if len(mat) != 6:
        use_matrix(product(mat, [1.0, 0.0, 0.0, 1.0, x, y]))
    else:
        mat = _love.turn(target, mat, 0, x, y)
func g_scale(sx, sy = nil):
    if len(mat) != 6:
        use_matrix(product(mat, [sx, 0.0, 0.0, sy ?? sx, 0.0, 0.0]))
    else:
        mat = _love.turn(target, mat, 1, sx, sy)
func g_rotate(r):
    if len(mat) != 6:
        let c = mth.cos(r)
        let s = mth.sin(r)
        use_matrix(product(mat, [c, s, -s, c, 0.0, 0.0]))
    else:
        mat = _love.turn(target, mat, 2, r, nil)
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
    let known = BLEND_OF[a ?? "alphamultiply"]
    let b = known[m] if known != nil else nil
    if b == nil:
        let name = name_blend(m, a ?? "alphamultiply")
        b = [name, [m, a ?? "alphamultiply"]]
        BLEND_OF[a ?? "alphamultiply"][m] = b
    blend_name = b[0]
    blend = b[1]
    target.set_blend(blend_name)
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
    pen_font = nil
    line_width = 1.0
    line_style = "smooth"
    line_join = "miter"
    point_size = 1.0
    blend = ["alpha", "alphamultiply"]
    blend_name = "alpha"
    shader = nil
    stencil_cmp = "always"
    stencil_ref = 0
    stencil_act = 0
    depth_cmp = "always"
    depth_write = false
    cull = "none"
    winding = "ccw"
    wire = false
    color_mask = [true, true, true, true]
    default_min = "linear"
    default_mag = "linear"
    default_mip = "linear"
    default_sharp = 0.0
    set_targets([], nil, 0)
func g_setDefaultFilter(min, mag = nil, aniso = 1):
    default_min = min
    default_mag = mag ?? min

func g_setDefaultMipmapFilter(mode = nil, sharpness = 0.0):
    if mode != nil:
        one_of("filter mode", mode, ["none", "linear", "nearest"])
    default_mip = nil if mode == "none" else mode
    default_sharp = sharpness ?? 0.0
func g_newMesh(a, b = nil, c = nil, d = nil):
    let v = _love.list(a) if is_list(a) else a
    if is_list(a) and (is_list(b) or type(b) in ["int", "float"] or is_instance(b, Data)):      # a vertex format comes first
        let fmt = [_love.list(f) for f in v]
        return Mesh(b if not is_list(b) else _love.list(b), c ?? "fan", fmt)
    return Mesh(v, b ?? "fan")
func formats(fill, names, no):
    let t = fill ?? {}
    for n in names:
        t[n] = n not in no
    return t
func g_getCanvasFormats(a = nil, b = nil):
    return formats(b if type(a) == "bool" else a, COLOR_FORMATS + DEPTH_FORMATS + ["normal", "hdr"], ["la8", "stencil8"] if a == true else ["la8"])
func fill_table(t, from_):
    let out = t ?? {}
    for k, v in from_:
        out[k] = v
    return out
func g_getStats(t = nil):
    if rend != nil:
        calls["drawcalls"] += rend.draws()
    return fill_table(t, calls)
export const graphics = {
    setColor: g_setColor, getColor: g_getColor, setBackgroundColor: g_setBackgroundColor, getBackgroundColor: g_getBackgroundColor, clear: g_clear,
    rectangle: g_rectangle, circle: g_circle, ellipse: g_ellipse, arc: g_arc, line: g_line, polygon: g_polygon, points: g_points,
    draw: g_draw, print: g_print, printf: g_printf,
    newImage: g_newImage, newCanvas: g_newCanvas, setCanvas: g_setCanvas, getCanvas: g_getCanvas, newQuad: g_newQuad,
    newFont: g_newFont, newImageFont: g_newImageFont, getFont: g_getFont, setFont: g_setFont, setNewFont: g_setNewFont,
    newText: g_newText,
    newSpriteBatch: (t, n = 1000, usage = nil) => SpriteBatch(t, n),
    newParticleSystem: (t, n = 1000) => ParticleSystem(t, n ?? 1000),
    newMesh: g_newMesh, newVideo: g_newVideo,
    push: g_push, pop: g_pop, origin: g_origin, translate: g_translate, scale: g_scale, rotate: g_rotate, shear: g_shear,
    applyTransform: t => use_matrix(product(mat, t.m)), replaceTransform: t => use_matrix(t.m),
    transformPoint: (x, y) => f32(through(mat, x, y)), inverseTransformPoint: (x, y) => f32(through(inverted(mat), x, y)),
    getStackDepth: () => len(stack),
    setScissor: g_setScissor, getScissor: () => scissor, intersectScissor: g_intersectScissor,
    setBlendMode: g_setBlendMode, getBlendMode: () => blend,
    setLineWidth: g_setLineWidth, getLineWidth: () => f32(line_width), setLineStyle: g_setLineStyle, getLineStyle: () => line_style,
    setLineJoin: g_setLineJoin, getLineJoin: () => line_join, setPointSize: g_setPointSize, getPointSize: () => f32(point_size),
    setDefaultFilter: g_setDefaultFilter, getDefaultFilter: () => [default_min, default_mag, 1],
    getWidth: () => screen.width(), getHeight: () => screen.height(), getDimensions: () => [screen.width(), screen.height()],
    getPixelWidth: () => screen.width(), getPixelHeight: () => screen.height(), getPixelDimensions: () => [screen.width(), screen.height()],
    getDPIScale: () => 1.0, isActive: () => win != nil or screen != nil and not real, isGammaCorrect: () => false, isCreated: () => win != nil or not real,
    reset: g_reset, present: () => on_present() if on_present != nil else nil, flushBatch: () => rend.settle() if rend != nil else nil, discard: (...a) => nil,
    setWireframe: g_setWireframe, isWireframe: () => wire, setColorMask: g_setColorMask, getColorMask: () => color_mask,
    getRendererInfo: () => ["OpenGL"] + _gl.gpu()[:3] if gpu > 0 else ["Sprint", "1.0", "Sprint", "software"],
    getSupported: (t = nil) => fill_table(t, {clampzero: true, fullnpot: true, glsl3: true, instancing: true, lighten: true, multicanvasformats: true, pixelshaderhighp: true, shaderderivatives: true}),
    getSystemLimits: (t = nil) => fill_table(t, {anisotropy: 1, canvasmsaa: 16 if gpu > 0 else 0, cubetexturesize: 16384, multicanvas: 8, pointsize: 1024, texturelayers: 2048, texturesize: 16384, volumetexturesize: 2048}),
    getTextureTypes: (t = nil) => fill_table(t, {"2d": true, array: true, cube: true, volume: true}),
    getCanvasFormats: g_getCanvasFormats, getImageFormats: (t = nil) => formats(t, COMPRESSED_FORMATS + DATA_FORMATS, UNREADABLE_FORMATS), getStats: g_getStats,
    newShader: (a = nil, b = nil) => Shader(a, b), setShader: g_setShader, getShader: () => shader, validateShader: g_validateShader,
    stencil: g_stencil, setStencilTest: g_setStencilTest, getStencilTest: () => [stencil_cmp, stencil_ref],
    setDepthMode: g_setDepthMode, getDepthMode: () => [depth_cmp, depth_write],
    setMeshCullMode: g_setCull, getMeshCullMode: () => cull, setFrontFaceWinding: g_setWinding, getFrontFaceWinding: () => winding,
    setDefaultMipmapFilter: g_setDefaultMipmapFilter, getDefaultMipmapFilter: () => [default_mip ?? "none", default_sharp],
    newArrayImage: g_newArrayImage, newCubeImage: g_newCubeImage, newVolumeImage: g_newVolumeImage,
    drawLayer: g_drawLayer, drawInstanced: g_drawInstanced,
    captureScreenshot: how => pending_shots.append(how)}
