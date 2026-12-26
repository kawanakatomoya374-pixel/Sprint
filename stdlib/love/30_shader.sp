# ---- shaders -----------------------------------------------------------------
# What LÖVE puts in front of a program's code (the names Texel, extern, love_ScreenSize, ...) is part of the compiler, src/lib/glsl.inc.
# is there `kind name (` in the code, with any white space between?
func has_function(code, kind, name):
    let at = 0
    while true:
        let i = code.find(kind, at)
        if i < 0:
            return false
        let j = i + len(kind)
        let k = j
        while k < len(code) and code[k] <= 32:
            k += 1
        if k > j and code[k:].starts_with(name):
            k += len(name)
            while k < len(code) and code[k] <= 32:
                k += 1
            if k < len(code) and code[k] == 40:
                return true
        at = j
func language(code):
    let t = code.trim_start()
    if not t.starts_with("#pragma language "):
        return "glsl1"
    let w = ""
    for cp in t[17:].codepoints():
        if not (cp >= 48 and cp <= 57 or cp >= 65 and cp <= 90 or cp >= 97 and cp <= 122):
            break
        w ..= str.from_codepoint(cp)
    return w
func shader_code(a, i):
    if a == nil:
        return nil
    if is_instance(a, FileData):
        return text_of(a.bytes)
    if type(a) != "string":
        return nil
    if len(a) < 1024 and "\n" not in a and f_info(a) != nil:
        return text_of(files.bytes(a))
    if len(a) > 0 and len(a) < 64 and "\n" not in a:
        let dot = a.find(".")
        if dot >= 0 and ";" not in a[dot:] and " " not in a[dot:]:
            fail(f"Could not open file {a}. Does not exist.")
    return a
func compiled(a, b):
    let codes = [c for c in [shader_code(a, 1), shader_code(b, 2)] if c != nil]
    if len(codes) == 0:
        fail(f"bad argument #1 to 'newShader' (string expected, got {got(a)})")
    let v = nil
    let p = nil
    for c in codes:
        if has_function(c, "vec4", "position"):
            v = c
        if has_function(c, "vec4", "effect"):
            p = c
        elif has_function(c, "void", "effect"):
            p = c
    if v == nil and p == nil:
        fail("bad argument #1 to 'newShader' (missing 'position' or 'effect' function?)")
    if len(codes) == 2 and (v == nil or p == nil):
        fail("Could not parse vertex shader code (missing 'position' function?)" if v == nil else "Could not parse pixel shader code (missing 'effect' function?)")
    let lang = language(p ?? v)
    if language(v ?? p) != lang:
        fail("vertex and pixel shader languages must match")
    if lang not in ["glsl1", "glsl3"]:
        fail(f"Invalid shader language: {lang}")
    try:
        return _gl.shader(v, p)
    catch e:
        fail(e.message)

export class Shader extends Base:
    let sh = nil
    let main = nil            # [kind of texture, compares depths?] of the texture that is drawn; nil: the code does not use it
    let info = {}
    func init(self, a, b):
        want_gpu()
        self.sh = compiled(a, b)
        self.info = {}
        let u = self.sh.uniform("MainTex")
        if u != nil:
            self.main = [["2d", "array", "cube", "volume"][u[4]], u[5] != 0]
    func about(self, name):
        if type(name) != "string":
            fail(f"bad argument #1 to 'send' (string expected, got {got(name)})")
        let u = self.info[name]
        if u == nil:
            u = self.sh.uniform(name)
            if u == nil or name.starts_with("gl_"):
                fail(f"Shader uniform '{name}' does not exist.\nA common error is to define but not use the variable.")
            self.info[name] = u
        return u
    func hasUniform(self, name):
        return self.sh.uniform(name) != nil
    func getWarnings(self):
        return "vertex shader:\npixel shader:\n"
    func send(self, name, ...a):
        self.give(name, a, false)
    func sendColor(self, name, ...a):
        let u = self.about(name)
        if u[0] != 1 or u[2] != 1 or u[1] < 3:
            fail("sendColor can only be used on vec3 or vec4 uniforms.")
        self.give(name, a, true)
    func give(self, name, a, colors):
        let about = self.about(name)
        if len(a) == 1 and not colors and (type(a[0]) == "float" or type(a[0]) == "int") and about[0] < 4 and about[1] * about[2] == 1:
            self.sh.send(name, a)
            return
        let [kind, rows, cols, count, dim, shadow] = about
        let columns = false
        if cols > 1:
            for i in range(min2(2, len(a))):
                if type(a[i]) == "string":
                    columns = one_of("matrix layout", a[i], ["row", "column"]) == "column"
                    a.remove_at(i)
                    break
        if len(a) > 0 and (is_instance(a[0], Data) or is_instance(a[0], ImageData)):
            self.give_bytes(name, a, columns)
            return
        let n = max2(min2(len(a), count), 1)
        if kind == 5:
            for i in range(n):
                let t = a[i] if i < len(a) else nil
                if not is_instance(t, Texture):
                    fail(f"bad argument #{i + 2} to 'send' (Texture expected, got {got(t)})")
                if DIM_NO[t.dim] != dim:
                    fail(f"bad argument #{i + 2} to 'send' (invalid texture type for uniform)")
                if not t.readable:
                    fail("Textures with non-readable formats cannot be sampled from in a shader.")
                if (t.cmp != nil) != (shadow != 0):
                    fail("Depth comparison samplers in shaders can only be used with depth textures which have depth comparison set." if shadow != 0 else "Depth textures which have depth comparison set can only be used with depth/shadow samplers in shaders.")
                self.sh.texture(name, i, t.px)
            return
        let what = "boolean" if kind == 4 else "number"
        let out = []
        for i in range(n):
            let v = a[i] if i < len(a) else nil
            if rows * cols == 1:
                check_uniform(v, what, i + 3)
                out.append(clamp1(v) if colors else v)
                continue
            if cols > 1 and is_instance(v, Transform):
                out.extend(wide(v.m))
                continue
            if type(v) != "array" and type(v) != "table":
                fail(f"bad argument #{i + 2} to 'send' (table expected, got {got(v)})")
            v = _love.list(v)
            if cols > 1:
                if len(v) > 0 and (type(v[0]) == "array" or type(v[0]) == "table"):
                    let all = []
                    for r in v:
                        all.extend(_love.list(r))
                    v = all
                if not columns:
                    v = [v[k % rows * cols + k // rows] if k % rows * cols + k // rows < len(v) else nil for k in range(rows * cols)]
            for k in range(rows * cols):
                let x = v[k] if k < len(v) else nil
                check_uniform(x, what, i + 3)
                out.append(clamp1(x) if colors else x)
        self.sh.send(name, out)
    func give_bytes(self, name, a, columns):
        let [kind, rows, cols, count, dim, shadow] = self.about(name)
        if kind == 5:
            fail("Uniform sampler values (textures) cannot be sent to Shaders via Data objects.")
        let b = _ldata.bytes(a[0].bytes_())
        let off = to_int((a[1] if len(a) > 1 else nil) ?? 0)
        let stride = rows * cols * 4
        if off < 0:
            fail("Offset cannot be negative.")
        if off >= len(b):
            fail("Offset must be less than the size of the Data.")
        let size = a[2] if len(a) > 2 else nil
        if size != nil:
            if size <= 0:
                fail("Size must be greater than 0.")
            if size > len(b) - off:
                fail("Size and offset must fit within the Data's bounds.")
            if size % stride != 0:
                fail(f"Size ({size}) must be a multiple of the uniform's size in bytes ({stride}).")
            if size > stride * count:
                fail("Size must not be greater than the uniform's total size in bytes.")
        else:
            size = min2((len(b) - off) // stride, count) * stride
        if size == 0:
            fail("Size to copy must be greater than 0.")
        let v = _gl.unpack(b.slice(off, off + size), [0.0 if kind == 1 else 1.0]) if kind == 1 else ints32(b, off, size // 4)
        if cols > 1 and not columns:
            let m = rows * cols
            v = [v[i // m * m + i % m % rows * cols + i % m // rows] for i in range(len(v))]
        self.sh.send(name, v)
    override func kinds(self):
        return ["Shader", "Object"]
func ints32(b, off, n):
    let out = []
    for i in range(n):
        let k = off + i * 4
        let v = b[k] | b[k + 1] << 8 | b[k + 2] << 16 | b[k + 3] << 24
        out.append(v - 4294967296 if v >= 2147483648 else v)
    return out
func check_uniform(v, what, i):
    let t = type(v)
    if (t == "bool") != (what == "boolean") or what == "number" and t != "int" and t != "float":
        fail(f"bad argument #{i - 1} to 'send' ({what} expected, got {got(v)})")
