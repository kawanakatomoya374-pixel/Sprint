# ffi: call C (and C++ exported with extern "C") from Sprint, LuaJIT style.
#
#   import ffi
#   ffi.cdef("double sqrt(double); int printf(const char *fmt, ...);")
#   let c = ffi.open(nil)              # the running program (libc, libm, ...); or ffi.open("libz.so.1")
#   let sqrt = c.fn("sqrt")
#   print(sqrt(2.0))
#
# Needs `--allow-ffi` (never available with --deterministic). It is unsafe by nature: a wrong
# declaration or address crashes the process. Calls support up to 6 integer/pointer and 8
# floating-point arguments, no structs by value, callbacks from a pool of 16 per return kind.
import _ffi
import sys

export const NULL = 0
let fins = {}      # ffi.gc finalizers by id
let fin_next = 1
export const consts = {}

const SIZE = {i8: 1, u8: 1, i16: 2, u16: 2, i32: 4, u32: 4, i64: 8, u64: 8, f32: 4, f64: 8, f80: 16, p: 8, s: 8}
const WORD = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"
const QUALS = ["const", "volatile", "extern", "static", "inline", "register", "restrict", "__restrict", "__restrict__", "__inline"]

# builtin fixed-width and size typedefs
const BASE_TYPEDEFS = {
    int8_t: "i8", uint8_t: "u8", int16_t: "i16", uint16_t: "u16", int32_t: "i32", uint32_t: "u32",
    int64_t: "i64", uint64_t: "u64", size_t: "u64", ssize_t: "i64", ptrdiff_t: "i64",
    intptr_t: "i64", uintptr_t: "u64", off_t: "i64", time_t: "i64", wchar_t: "i32"
}

let typedefs = {}
let structs = {}
let protos = {}
let live = {}

func fail(msg):
    throw error("ValueError", "ffi.cdef: " .. msg)

func align_up(n, a):
    return (n + a - 1) // a * a

# ---- tokenizer ---------------------------------------------------------------------
func tokenize(src):
    let toks = []
    let i = 0
    let n = len(src)
    while i < n:
        let c = src.slice(i, i + 1)
        if c == " " or c == "\n" or c == "\t" or c == "\r":
            i += 1
        elif c == "/" and src.slice(i + 1, i + 2) == "/":
            while i < n and src.slice(i, i + 1) != "\n":
                i += 1
        elif c == "/" and src.slice(i + 1, i + 2) == "*":
            let rest = src.slice(i + 2, n)
            let k = rest.find("*/")
            if k < 0:
                fail("unterminated comment")
            i = i + 2 + k + 2
        elif WORD.contains(c):
            let j = i
            while j < n and WORD.contains(src.slice(j, j + 1)):
                j += 1
            toks.append(src.slice(i, j))
            i = j
        elif c == "." and src.slice(i, i + 3) == "...":
            toks.append("...")
            i += 3
        else:
            toks.append(c)
            i += 1
    return toks

func is_word(t):
    return t != nil and WORD.contains(t.slice(0, 1))

func parse_number(t):
    if t.starts_with("0x") or t.starts_with("0X"):
        let v = 0
        for ch in t.slice(2, len(t)).split(""):
            v = v * 16 + "0123456789abcdef".find(ch.lower())
        return v
    return to_int(t)

class Parser:
    let toks = []
    let pos = 0
    func init(self, toks):
        self.toks = toks
    func peek(self, k = 0):
        if self.pos + k >= len(self.toks):
            return nil
        return self.toks[self.pos + k]
    func next(self):
        let t = self.peek()
        if t == nil:
            fail("unexpected end of declaration")
        self.pos += 1
        return t
    func accept(self, t):
        if self.peek() == t:
            self.pos += 1
            return true
        return false
    func expect(self, t):
        let g = self.next()
        if g != t:
            fail("expected '" .. t .. "', found '" .. g .. "'")
        return g

# ---- types -------------------------------------------------------------------------
# A type description: {code, ptr, st, plain_char, fnp}
#   code  scalar code (i8..f64, v) of the base; st  struct layout; ptr  pointer depth;
#   fnp   function prototype when this is a pointer to function

func scalar(code):
    return {code: code, ptr: 0, st: nil, plain_char: false, fnp: nil}

# System V x86-64 classification of a struct of at most 16 bytes: one class per eightbyte,
# "D" when every scalar in it is a float/double, otherwise "I"
func classify(st):
    let cls = ["", ""]
    collect_classes(st, 0, cls)
    let out = ""
    for k in range((st.size + 7) // 8):
        out = out .. ("D" if cls[k] == "D" else "I")
    return out

func collect_classes(st, base, cls):
    for name in st.order:
        let f = st.fields[name]
        let count = f.n if f.n > 0 else 1
        for i in range(count):
            let off = base + f.off + i * f.esize
            if f.st != nil:
                collect_classes(f.st, off, cls)
            elif f.code == "f80" and f.ptr == 0:
                fail("a struct containing long double cannot be passed or returned by value")
            else:
                let k = off // 8
                let c = "D" if (f.code == "f32" or f.code == "f64") else "I"
                if cls[k] == "" or c == "I":
                    cls[k] = c

# AAPCS64 homogeneous floating-point aggregate: one to four members, all float or all double (nested structs and arrays
# flattened). Returns "<n><f|d>" or "".
func hfa_leaves(st, acc):
    if st.union:
        return false
    for name in st.order:
        let f = st.fields[name]
        let count = f.n if f.n > 0 else 1
        if f.st != nil:
            for i in range(count):
                if not hfa_leaves(f.st, acc):
                    return false
        elif f.code == "f32" or f.code == "f64":
            for i in range(count):
                acc.append(f.code)
        else:
            return false
    return true

func hfa(st):
    let acc = []
    if not hfa_leaves(st, acc) or len(acc) < 1 or len(acc) > 4:
        return ""
    for c in acc:
        if c != acc[0]:
            return ""
    return to_string(len(acc)) .. ("d" if acc[0] == "f64" else "f")

const A64 = _ffi.abi() == "aarch64"

func wire(d, what):
    if d.ptr > 0:
        if d.ptr == 1 and d.code == "i8" and d.plain_char and d.st == nil:
            return "s"
        return "p"
    if d.st != nil:
        if A64:
            let h = hfa(d.st)
            if h != "":
                return "S" .. to_string(d.st.size) .. "H" .. h
            if d.st.size > 16:
                return "S" .. to_string(d.st.size) .. "M"
            let cls = ""
            for k in range((d.st.size + 7) // 8):
                cls = cls .. "I"
            return "S" .. to_string(d.st.size) .. cls
        if d.st.size > 16:
            return "S" .. to_string(d.st.size) .. "M"
        return "S" .. to_string(d.st.size) .. classify(d.st)
    return d.code

func parse_base(p):
    let uns = false
    let longs = 0
    let short = false
    let word = nil
    let td = nil
    let st = nil
    let any = false
    while true:
        let t = p.peek()
        if t == nil:
            break
        if QUALS.contains(t):
            p.next()
        elif t == "unsigned":
            p.next()
            uns = true
            any = true
        elif t == "signed":
            p.next()
            any = true
        elif t == "long":
            p.next()
            longs += 1
            any = true
        elif t == "short":
            p.next()
            short = true
            any = true
        elif t == "char" or t == "int" or t == "float" or t == "double" or t == "void" or t == "_Bool" or t == "bool":
            p.next()
            word = t
            any = true
        elif t == "struct" or t == "union":
            p.next()
            let is_union = t == "union"
            let tag = nil
            if is_word(p.peek()):
                tag = p.next()
            if p.peek() == "{":
                st = parse_struct_body(p, tag, is_union)
            else:
                if tag == nil:
                    fail("expected a struct or union name")
                st = structs[tag] if has(structs, tag) else nil
                if st == nil:
                    st = {name: tag, size: 0, align: 1, fields: {}, order: [], incomplete: true}
                    structs[tag] = st
            any = true
        elif t == "enum":
            p.next()
            if is_word(p.peek()) and p.peek() != "{":
                p.next()
            if p.peek() == "{":
                parse_enum_body(p)
            word = "int"
            any = true
        elif not any and word == nil and has(typedefs, t):
            p.next()
            td = typedefs[t]
            any = true
        elif not any and word == nil and has(structs, t):
            p.next()
            st = structs[t]
            any = true
        elif not any and word == nil and has(BASE_TYPEDEFS, t):
            p.next()
            td = scalar(BASE_TYPEDEFS[t])
            any = true
        else:
            break
    if not any:
        fail("expected a type, found '" .. to_string(p.peek()) .. "'")
    if td != nil:
        return {code: td.code, ptr: td.ptr, st: td.st, plain_char: td.plain_char, fnp: td.fnp}
    if st != nil:
        return {code: "p", ptr: 0, st: st, plain_char: false, fnp: nil}
    let code = "i32"
    let plain = false
    if word == "void":
        code = "v"
    elif word == "float":
        code = "f32"
    elif word == "double":
        code = "f80" if longs >= 1 else "f64"
    elif word == "_Bool" or word == "bool":
        code = "u8"
    elif word == "char":
        code = "u8" if uns else "i8"
        plain = not uns
    elif short:
        code = "u16" if uns else "i16"
    elif longs >= 1:
        code = "u64" if uns else "i64"
    else:
        code = "u32" if uns else "i32"
    return {code: code, ptr: 0, st: nil, plain_char: plain, fnp: nil}

func parse_enum_body(p):
    p.expect("{")
    let v = 0
    while p.peek() != "}":
        let name = p.next()
        if p.accept("="):
            let neg = p.accept("-")
            v = parse_number(p.next())
            if neg:
                v = -v
        consts[name] = v
        v += 1
        if not p.accept(","):
            break
    p.expect("}")

# a declarator: stars, a name (optional), array dims or a parameter list or "(*name)(params)"
func parse_declarator(p, base):
    let d = {code: base.code, ptr: base.ptr, st: base.st, plain_char: base.plain_char, fnp: base.fnp}
    while p.peek() == "*":
        p.next()
        d.ptr += 1
        while p.peek() != nil and QUALS.contains(p.peek()):
            p.next()
    let name = nil
    let arr = 0
    let params = nil
    if p.peek() == "(" and p.peek(1) == "*":
        p.next()
        p.next()
        if is_word(p.peek()):
            name = p.next()
        p.expect(")")
        let ps = parse_params(p)
        let ret = {code: d.code, ptr: d.ptr, st: d.st, plain_char: d.plain_char, fnp: nil}
        d = {code: "p", ptr: 1, st: nil, plain_char: false, fnp: make_proto(ret, ps, "callback")}
    else:
        if is_word(p.peek()):
            name = p.next()
        if p.peek() == "(":
            params = parse_params(p)
        else:
            while p.accept("["):
                if p.peek() == "]":
                    arr = -1
                else:
                    let n = parse_number(p.next())
                    arr = n if arr <= 0 else arr * n
                p.expect("]")
    return {name: name, d: d, arr: arr, params: params}

# parameters: returns {types: [desc], variadic}
func parse_params(p):
    p.expect("(")
    let types = []
    let variadic = false
    if p.peek() == "void" and p.peek(1) == ")":
        p.next()
    while p.peek() != ")":
        if p.accept("..."):
            variadic = true
            break
        let base = parse_base(p)
        let dc = parse_declarator(p, base)
        let d = dc.d
        if dc.arr != 0:
            d.ptr += 1
        types.append(d)
        if not p.accept(","):
            break
    p.expect(")")
    return {types: types, variadic: variadic}

func make_proto(ret, ps, name):
    let args = []
    let kinds = []
    let byval = []
    for t in ps.types:
        args.append(wire(t, name))
        kinds.append(t.fnp)
        byval.append(t.st != nil and t.ptr == 0)
    # a struct returned by value: <= 16 bytes in registers, larger through a hidden pointer
    let ret_val = nil
    let sret = false
    let r = ""
    if ret.st != nil and ret.ptr == 0:
        ret_val = ret.st
        if ret.st.size > 16 and not A64:
            sret = true
            r = "p"
        else:
            r = wire(ret, name)
    else:
        r = wire(ret, name)
    let argst = []
    for t in ps.types:
        argst.append(t.st if (t.st != nil and t.ptr == 0) else nil)
    # what a callback with this prototype sees: structs by value stay structs (even above 16 bytes: no hidden pointer parameter)
    let csig = wire(ret, name) .. ":" .. args.join(",")
    let wargs = args
    if sret:
        wargs = args.copy()
        wargs.insert(0, "p")
    let sig = r .. ":" .. wargs.join(",")
    if ps.variadic:
        sig = sig .. ("..." if len(wargs) == 0 else ",...")
    let ret_st = ret.st if ret.ptr == 1 else nil
    return {name: name, sig: sig, ret: r, args: args, fnp: kinds, variadic: ps.variadic, ret_st: ret_st, ret_val: ret_val, sret: sret, byval: byval, argst: argst, csig: csig}

func scalar_size(d):
    if d.ptr > 0:
        return 8
    if d.st != nil:
        return d.st.size
    return SIZE[d.code]

func scalar_align(d):
    if d.ptr > 0:
        return 8
    if d.st != nil:
        return d.st.align
    return SIZE[d.code]

func parse_struct_body(p, tag, is_union = false):
    p.expect("{")
    let lay = {name: tag, size: 0, align: 1, fields: {}, order: [], incomplete: false, union: is_union}
    if tag != nil:
        structs[tag] = lay
    let off = 0
    let bitpos = -1   # next free bit of the open bit-field run (-1: none)
    while p.peek() != "}":
        let base = parse_base(p)
        while true:
            let dc = parse_declarator(p, base)
            let bits = 0
            if p.accept(":"):
                bits = parse_number(p.next())
            if dc.name == nil and bits == 0:
                fail("unnamed struct member")
            if dc.params != nil:
                fail("function members are not supported")
            let d = dc.d
            if d.st != nil and d.ptr == 0 and d.st.incomplete:
                fail("member '" .. dc.name .. "' has an incomplete struct type")
            if d.code == "v" and d.ptr == 0:
                fail("member '" .. dc.name .. "' has type void")
            let esize = scalar_size(d)
            let al = scalar_align(d)
            let n = dc.arr if dc.arr > 0 else 0
            if bits > 0:
                if d.ptr > 0 or d.st != nil or n > 0 or d.code == "f32" or d.code == "f64" or bits > esize * 8:
                    fail("invalid bit-field '" .. to_string(dc.name) .. "'")
                # SysV layout: the field takes the next free bits unless it would straddle a unit of its own type
                let ubits = esize * 8
                if bitpos < 0:
                    bitpos = off * 8
                if is_union:
                    bitpos = 0
                elif bitpos % ubits + bits > ubits:
                    bitpos = align_up(bitpos, ubits)
                if dc.name != nil:
                    lay.fields[dc.name] = {off: (bitpos // ubits) * esize, code: d.code, esize: esize, n: 0, st: nil, pst: nil, bits: bits, shift: bitpos % ubits}
                    lay.order.append(dc.name)
                    if al > lay.align:
                        lay.align = al
                bitpos += bits
                let endb = (bitpos + 7) // 8
                if is_union:
                    if endb > off:
                        off = endb
                    bitpos = -1
                else:
                    off = endb
            else:
                bitpos = -1
                let at = 0
                if not is_union:
                    off = align_up(off, al)
                    at = off
                let w = "p" if d.ptr > 0 else d.code
                if d.ptr == 1 and d.code == "i8" and d.plain_char and n == 0:
                    w = "s"
                lay.fields[dc.name] = {off: at, code: w, esize: esize, n: n, st: d.st if d.ptr == 0 else nil, pst: d.st if d.ptr == 1 else nil, bits: 0, shift: 0}
                lay.order.append(dc.name)
                let total = esize * (n if n > 0 else 1)
                if is_union:
                    if total > off:
                        off = total
                else:
                    off += total
                if al > lay.align:
                    lay.align = al
            if not p.accept(","):
                break
        p.expect(";")
    p.expect("}")
    lay.size = align_up(off, lay.align)
    # plain numeric fields, for the interpreter's native field access: name -> offset | type code << 32
    let fast = {}
    for name in lay.order:
        let f = lay.fields[name]
        if f.n == 0 and f.st == nil and f.bits == 0 and f.code != "s":
            let tc = _ffi.tcode(f.code)
            if tc > 0 and tc <= 11:
                fast[name] = f.off | (tc << 32)
    lay["fast"] = fast
    return lay

# ---- cdef --------------------------------------------------------------------------
# Declare C types and functions. Supported: function prototypes (incl. `...`), struct, enum,
# typedef (incl. function pointers), pointers, fixed arrays in structs, `long double` (x86-64: code "f80", 16 bytes,
# passed on the stack / returned in st(0); Sprint sees it as a float, i.e. rounded to double; not inside by-value structs).
export func cdef(src):
    let p = Parser(tokenize(src))
    while p.peek() != nil:
        if p.accept(";"):
            continue
        if p.peek() == "typedef":
            p.next()
            let base = parse_base(p)
            while true:
                let dc = parse_declarator(p, base)
                if dc.name == nil:
                    fail("typedef without a name")
                let d = dc.d
                if dc.arr != 0:
                    fail("array typedefs are not supported")
                if d.st != nil and d.st.name == nil:
                    d.st.name = dc.name
                    structs[dc.name] = d.st
                typedefs[dc.name] = d
                if not p.accept(","):
                    break
            p.expect(";")
            continue
        let base = parse_base(p)
        if p.peek() == ";":
            p.next()
            continue
        let dc = parse_declarator(p, base)
        if dc.params == nil:
            fail("global variables are not supported ('" .. to_string(dc.name) .. "')")
        if dc.name == nil:
            fail("function without a name")
        protos[dc.name] = make_proto(dc.d, dc.params, dc.name)
        p.expect(";")

# prototype from a standalone declaration like "double hyp(double, double)" or "int (*)(int)"
func proto_from(decl):
    let p = Parser(tokenize(decl))
    let base = parse_base(p)
    let dc = parse_declarator(p, base)
    if dc.fnp != nil:
        return dc.fnp
    if dc.params == nil:
        fail("not a function declaration: " .. decl)
    return make_proto(dc.d, dc.params, to_string(dc.name))

# ---- addresses, buffers, views -------------------------------------------------------
# address of an int, a view (Arr / Struct), an ffi buffer or a string's bytes
export func addr(x):
    if type(x) == "int":
        return x
    if type(x) == "nil":
        return 0
    if type(x) == "instance":
        return x.addr()
    if type(x) == "native":
        return x.ptr()
    throw error("TypeError", "cannot take the address of a " .. type(x))

export class Arr:
    let kind = "arr"
    let base = 0
    let code = "i32"
    let esize = 4
    let n = 0
    let tc = 0
    let keep = nil
    let guard = nil
    func init(self, base, code, n, keep = nil):
        self.base = base
        self.code = code
        self.tc = _ffi.tcode(code)
        self.esize = SIZE[code]
        self.n = n
        self.keep = keep
    func addr(self):
        return self.base
    func count(self):
        return self.n
    func at(self, i):
        if type(i) != "int" or i < 0 or i >= self.n:
            throw error("IndexError", "ffi array index " .. to_string(i) .. " out of range 0.." .. to_string(self.n - 1))
        return self.base + i * self.esize
    func slow_get(self, i):
        return _ffi.peek(self.at(i), self.code)
    func slow_set(self, i, v):
        if self.code == "p":
            v = addr(v)
        _ffi.poke(self.at(i), self.code, v)
    # get / set go through a[i] so the native (and JIT-inlined) element access is used
    func get(self, i = 0):
        return self[i]
    func set(self, i, v):
        self[i] = v
    # a[i] / a[i] = v / len(a): the fallback of the native fast path
    func __index(self, i):
        return self.slow_get(i)
    func __setindex(self, i, v):
        self.slow_set(i, v)
    func __len(self):
        return self.n
    func to_array(self):
        return [_ffi.peek(self.base + i * self.esize, self.code) for i in range(self.n)]
    func fill_from(self, xs):
        if len(xs) > self.n:
            throw error("IndexError", "too many initial values for the ffi array")
        for i in range(len(xs)):
            self.set(i, xs[i])
    # the bytes up to the first NUL (for char arrays); `n` limits the read
    func str(self, limit = nil):
        let m = self.n * self.esize
        if limit != nil and limit < m:
            m = limit
        let s = _ffi.string_at(self.base, m)
        let z = s.find("\0")
        return s if z < 0 else s.slice(0, z)

# bit-field access: the storage unit is read/written as an unsigned integer of the declared width, then masked / sign-extended
func unit_code(f):
    return "u" .. to_string(f.esize * 8)

func bit_get(a, f):
    let u = _ffi.peek(a, unit_code(f))
    let m = (1 << f.bits) - 1
    let v = (u >> f.shift) & m
    if f.code.slice(0, 1) == "i" and v >= (1 << (f.bits - 1)):
        v -= 1 << f.bits
    return v

func bit_set(a, f, v):
    if type(v) != "int":
        throw error("TypeError", "a bit-field takes an integer")
    let m = (1 << f.bits) - 1
    let u = _ffi.peek(a, unit_code(f))
    u = (u & ~(m << f.shift)) | ((v & m) << f.shift)
    _ffi.poke(a, unit_code(f), u)

func meta_of(layout):
    return layout["meta"] if has(layout, "meta") else nil

export class Struct:
    let kind = "struct"
    let layout = nil
    let base = 0
    let fast = nil
    let keep = nil
    let guard = nil
    let owned = []
    func init(self, layout, base, keep = nil):
        self.layout = layout
        self.fast = layout["fast"] if has(layout, "fast") else nil
        self.base = base
        self.keep = keep
    func addr(self):
        return self.base
    func size(self):
        return self.layout.size
    func field(self, name):
        if not has(self.layout.fields, name):
            throw error("NameError", "struct " .. to_string(self.layout.name) .. " has no field '" .. to_string(name) .. "'")
        return self.layout.fields[name]
    # s.x / s.x = v: attribute notation for fields (Struct's own members -- addr, size, get, set, ... -- win; use get/set for a field of that name)
    func __get(self, name):
        if not has(self.layout.fields, name):
            let mt = meta_of(self.layout)
            if mt != nil and has(mt, "__index"):
                let ix = mt["__index"]
                if type(ix) == "table":
                    if has(ix, name):
                        let fn = ix[name]
                        let me = self
                        return (...a) => fn(me, ...a)
                elif type(ix) == "function":
                    return ix(self, name)
        return self.get(name)
    func __set(self, name, v):
        if not has(self.layout.fields, name):
            let mt = meta_of(self.layout)
            if mt != nil and has(mt, "__newindex"):
                mt["__newindex"](self, name, v)
                return nil
        self.set(name, v)
    func meta_op(self, op, o, rev):
        let mt = meta_of(self.layout)
        if mt != nil and has(mt, op):
            return mt[op](o, self) if rev else mt[op](self, o)
        throw error("TypeError", "struct " .. to_string(self.layout.name) .. " does not support " .. op)
    func __add(self, o):
        return self.meta_op("__add", o, false)
    func __sub(self, o):
        return self.meta_op("__sub", o, false)
    func __mul(self, o):
        return self.meta_op("__mul", o, false)
    func __div(self, o):
        return self.meta_op("__div", o, false)
    func __mod(self, o):
        return self.meta_op("__mod", o, false)
    func __radd(self, o):
        return self.meta_op("__add", o, true)
    func __rsub(self, o):
        return self.meta_op("__sub", o, true)
    func __rmul(self, o):
        return self.meta_op("__mul", o, true)
    func __rdiv(self, o):
        return self.meta_op("__div", o, true)
    func __len(self):
        let mt = meta_of(self.layout)
        if mt != nil and has(mt, "__len"):
            return mt["__len"](self)
        return self.layout.size
    func tostring(self):
        let mt = meta_of(self.layout)
        if mt != nil and has(mt, "__tostring"):
            return mt["__tostring"](self)
        return "struct " .. to_string(self.layout.name)
    # value of a field (arrays take an index; nested structs return a view; pointers return an int)
    func get(self, name, i = nil):
        let f = self.field(name)
        let a = self.base + f.off
        if f.n > 0:
            if i == nil:
                if f.st != nil:
                    throw error("TypeError", "field '" .. name .. "' is an array of structs; pass an index")
                return Arr(a, f.code, f.n, self.keep)
            if type(i) != "int" or i < 0 or i >= f.n:
                throw error("IndexError", "index " .. to_string(i) .. " out of range for field '" .. name .. "'")
            a += i * f.esize
        if f.st != nil:
            return Struct(f.st, a, self.keep)
        if f.bits > 0:
            return bit_get(a, f)
        if f.code == "s":
            let ptr = _ffi.peek(a, "i64")
            return nil if ptr == 0 else _ffi.string_at(ptr)
        return _ffi.peek(a, "i64" if f.code == "p" else f.code)
    func set(self, name, v, i = nil):
        let f = self.field(name)
        let a = self.base + f.off
        if f.n > 0:
            if i == nil or type(i) != "int" or i < 0 or i >= f.n:
                throw error("IndexError", "field '" .. name .. "' is an array; pass an index in 0.." .. to_string(f.n - 1))
            a += i * f.esize
        if f.st != nil:
            throw error("TypeError", "cannot assign a struct field; set its members")
        if f.bits > 0:
            bit_set(a, f, v)
            return nil
        if f.code == "s" or f.code == "p":
            if type(v) == "string":
                let b = cstr(v)
                self.owned.append(b)
                v = b.addr()
            else:
                v = addr(v)
            _ffi.poke(a, "i64", v)
        else:
            _ffi.poke(a, f.code, v)
    # a char-array field as a string
    func str(self, name):
        let v = self.get(name)
        return v.str() if type(v) == "instance" else v
    func to_table(self):
        let t = {}
        for name in self.layout.order:
            let f = self.layout.fields[name]
            if f.st == nil and f.n == 0:
                t[name] = self.get(name)
            elif f.st == nil:
                t[name] = self.get(name).to_array()
        return t

func alloc_view(nbytes):
    return _ffi.alloc(nbytes)

# an array of structs: a[i] is a Struct view of element i
export class StructArr:
    let kind = "structarr"
    let layout = nil
    let base = 0
    let n = 0
    let keep = nil
    let guard = nil
    func init(self, layout, base, n, keep = nil):
        self.layout = layout
        self.base = base
        self.n = n
        self.keep = keep
    func addr(self):
        return self.base
    func count(self):
        return self.n
    func get(self, i):
        if type(i) != "int" or i < 0 or i >= self.n:
            throw error("IndexError", "ffi array index " .. to_string(i) .. " out of range 0.." .. to_string(self.n - 1))
        return Struct(self.layout, self.base + i * self.layout.size, self.keep)
    func __index(self, i):
        return self.get(i)
    func __len(self):
        return self.n

# a pointer with an element type (scalar code, struct layout, or void): p[i], p + n, p - n, p - q, p.addr()
export class Ptr:
    let kind = "ptr"
    let base = 0
    let code = "i8"
    let esize = 1
    let layout = nil
    let tc = -1
    let keep = nil
    let guard = nil
    func init(self, base, code, esize, layout = nil, keep = nil):
        self.base = base
        self.code = code
        self.tc = -1 if layout != nil else _ffi.tcode(code)
        self.esize = esize
        self.layout = layout
        self.keep = keep
    func addr(self):
        return self.base
    func is_null(self):
        return self.base == 0
    func at(self, i):
        if self.base == 0:
            throw error("ValueError", "null pointer dereference")
        return self.base + i * self.esize
    func get(self, i = 0):
        let a = self.at(i)
        if self.layout != nil:
            return Struct(self.layout, a, self.keep)
        if self.code == "s":
            let q = _ffi.peek(a, "i64")
            return nil if q == 0 else _ffi.string_at(q)
        return _ffi.peek(a, "i64" if self.code == "p" else self.code)
    func set(self, i, v):
        if self.layout != nil:
            throw error("TypeError", "cannot assign a struct through a pointer; set its members")
        if self.code == "p" or self.code == "s":
            v = addr(v)
            _ffi.poke(self.at(i), "i64", v)
        else:
            _ffi.poke(self.at(i), self.code, v)
    func __index(self, i):
        return self.get(i)
    func __setindex(self, i, v):
        self.set(i, v)
    func __add(self, n):
        return Ptr(self.base + n * self.esize, self.code, self.esize, self.layout, self.keep)
    func __radd(self, n):
        return Ptr(self.base + n * self.esize, self.code, self.esize, self.layout, self.keep)
    func __sub(self, o):
        if type(o) == "int":
            return Ptr(self.base - o * self.esize, self.code, self.esize, self.layout, self.keep)
        return (self.base - addr(o)) // self.esize
    # a pointer to a struct also reads its fields: p.x
    func __get(self, name):
        if self.layout == nil:
            throw error("NameError", "pointer has no member '" .. to_string(name) .. "'")
        return self.get(0).get(name)
    func __set(self, name, v):
        if self.layout == nil:
            throw error("NameError", "pointer has no member '" .. to_string(name) .. "'")
        self.get(0).set(name, v)
    # a C string at the pointer, or n bytes
    func str(self, n = nil):
        return string(self.base, n)

# a NUL-terminated copy of a string, as a char array
export func cstr(s):
    let b = alloc_view(len(s) + 1)
    b.put(0, s)
    return Arr(b.ptr(), "i8", len(s) + 1, b)

# typed array: ffi.array("i32", 4, [1, 2, 3, 4])
export func array(code, n, init = nil):
    if len(fins) > 0:
        collect()
    if not has(SIZE, code) or code == "s":
        throw error("ValueError", "unknown array element type '" .. to_string(code) .. "'")
    let b = alloc_view(n * SIZE[code])
    let a = Arr(b.ptr(), code, n, b)
    if init != nil:
        a.fill_from(init)
    return a

# view over foreign memory (no bounds beyond n, nothing is freed)
export func view(address, code, n):
    return Arr(address, code, n, nil)

func type_of(text):
    let p = Parser(tokenize(text))
    let base = parse_base(p)
    let dc = parse_declarator(p, base)
    return dc

# ffi.new("struct Point"), ffi.new("Point", {x: 1, y: 2}), ffi.new("int[8]", [1, 2]), ffi.new("double"),
# ffi.new("int[?]", n, [init]) (variable length), ffi.new("struct P[3]", [{x: 1}, ...]); `text` may also be a ffi.typeof(...) type
export func new(text, init = nil, init2 = nil):
    if len(fins) > 0:
        collect()
    if type(text) == "instance":
        text = text.text
    if text.find("[?]") >= 0:
        if type(init) != "int" or init < 0:
            throw error("TypeError", "a variable-length array type needs its element count: ffi.new(\"int[?]\", n)")
        text = text.replace("[?]", "[" .. to_string(init) .. "]")
        init = init2
    let dc = type_of(text)
    let d = dc.d
    if d.ptr > 0 or dc.params != nil:
        let b = alloc_view(8)
        let a = Arr(b.ptr(), "p", 1, b)
        if init != nil:
            a.set(0, init)
        return a
    if dc.arr > 0:
        if d.st != nil:
            let b = alloc_view(d.st.size * dc.arr)
            let sa = StructArr(d.st, b.ptr(), dc.arr, b)
            if init != nil:
                if len(init) > dc.arr:
                    throw error("IndexError", "too many initial values for the ffi array")
                for i in range(len(init)):
                    let e = sa.get(i)
                    for k, v in init[i]:
                        e.set(k, v)
            return sa
        return array(d.code, dc.arr, init)
    if d.st != nil:
        let b = alloc_view(d.st.size)
        let s = Struct(d.st, b.ptr(), b)
        if init != nil:
            for k, v in init:
                s.set(k, v)
        return s
    let b = alloc_view(SIZE[d.code])
    let a = Arr(b.ptr(), d.code, 1, b)
    if init != nil:
        a.set(0, init)
    return a

# a view of a C type at an address: scalars and pointers are one-element arrays (get(0) / set(0, v)), "T[n]" an array, a struct / union a Struct
func view_of(text, address):
    let dc = type_of(text)
    let d = dc.d
    if d.ptr > 0 or dc.params != nil:
        return Arr(address, "p", 1, nil)
    if dc.arr > 0:
        if d.st != nil:
            return StructArr(d.st, address, dc.arr, nil)
        return Arr(address, d.code, dc.arr, nil)
    if d.st != nil:
        return Struct(d.st, address, nil)
    return Arr(address, d.code, 1, nil)

export func at(text, address):
    return view_of(text, addr(address))

# the address behind a pointer-like value (and what keeps it alive): int, nil, view, Ptr, buffer or string
func ptr_src(v):
    if type(v) == "string":
        let b = cstr(v)
        return [b.addr(), b]
    return [addr(v), nil]

func int_wrap(code, v):
    let b = alloc_view(8)
    _ffi.poke(b.ptr(), code, v)
    return _ffi.peek(b.ptr(), code)

# ffi.cast("struct Point", p): a Struct window at p; ffi.cast("int *", p) / ("void *", x) / ("char *", s): a Ptr (p[i], p + n, p.str());
# ffi.cast("uint8_t", 300) / ("double", 3) / ("int", 2.9): the number converted as C would
export func cast(text, v):
    if type(text) == "instance":
        text = text.text
    let dc = type_of(text)
    let d = dc.d
    if dc.arr > 0 or dc.params != nil and d.ptr == 0:
        throw error("TypeError", "ffi.cast cannot cast to an array or function type")
    if d.ptr > 0:
        let src = ptr_src(v)
        if d.ptr == 1 and d.st != nil:
            return Struct(d.st, src[0], src[1])
        if d.ptr == 1 and d.code != "v" and d.code != "s" and d.code != "p":
            return Ptr(src[0], d.code, SIZE[d.code], nil, src[1])
        return Ptr(src[0], "p" if d.ptr > 1 else "i8", 8 if d.ptr > 1 else 1, nil, src[1])
    if d.st != nil:
        return Struct(d.st, addr(v), nil)
    if d.code == "f32" or d.code == "f64":
        return to_float(v)
    if d.code == "v":
        return nil
    if type(v) == "float":
        v = to_int(v)
    return int_wrap(d.code, addr(v) if type(v) == "instance" else v)

# a C type as a value: ffi.typeof("struct P").new({x: 1}), .size, .align, .cast(p); also accepted by new / cast / sizeof / istype
export class CType:
    let text = ""
    let size = 0
    let align = 1
    func init(self, text):
        self.text = text
        self.size = sizeof(text)
        self.align = alignof(text)
    func new(self, init = nil, init2 = nil):
        return new(self.text, init, init2)
    func cast(self, v):
        return cast(self.text, v)

export func typeof(text):
    if type(text) == "instance":
        return text
    return CType(text)

func kind_of(o):
    try:
        return o.kind
    catch e:
        return ""

# does `obj` have the C type? (Struct of that layout, array / pointer of the element type, a number for a scalar type)
export func istype(text, obj):
    if type(text) == "instance":
        text = text.text
    let dc = type_of(text)
    let d = dc.d
    let o = type(obj)
    if d.ptr == 0 and dc.arr == 0 and dc.params == nil:
        if d.st != nil:
            return kind_of(obj) == "struct" and obj.layout == d.st
        if d.code == "f32" or d.code == "f64":
            return o == "float"
        return o == "int"
    let k = kind_of(obj)
    if dc.arr > 0:
        if d.st != nil:
            return k == "structarr" and obj.layout == d.st and obj.n == dc.arr
        return k == "arr" and obj.code == d.code and obj.n == dc.arr
    if k == "ptr":
        if d.ptr == 1 and d.st != nil:
            return obj.layout == d.st
        if d.ptr == 1 and d.code != "v":
            return obj.code == d.code and obj.layout == nil
        return true
    return k == "struct" and d.ptr == 1 and d.st != nil and obj.layout == d.st

export func sizeof(text):
    if type(text) == "instance":
        text = text.text
    let dc = type_of(text)
    let d = dc.d
    if dc.arr > 0:
        return scalar_size(d) * dc.arr
    return scalar_size(d)

export func alignof(text):
    if type(text) == "instance":
        text = text.text
    let dc = type_of(text)
    return scalar_align(dc.d)

export func offsetof(text, field):
    if type(text) == "instance":
        text = text.text
    let dc = type_of(text)
    if dc.d.st == nil or not has(dc.d.st.fields, field):
        throw error("NameError", "no such struct field")
    return dc.d.st.fields[field].off

# string from an address or char array (n bytes, or up to the NUL)
export func string(x, n = nil):
    let a = addr(x)
    if a == 0:
        return nil
    return _ffi.string_at(a) if n == nil else _ffi.string_at(a, n)

# finalizers: ffi.gc(view, fn) calls fn(address) after `view` (an Arr / Struct from ffi.new, ffi.cast ...) has been collected;
# it returns the view. The finalizers run on the next ffi.collect(), which ffi.new / ffi.array / ffi.gc call themselves
# (the GC only queues them: Sprint code never runs inside a sweep). Finalizers still pending when the program ends do not run.
export func gc(obj, fn):
    if type(fn) != "function":
        throw error("TypeError", "ffi.gc needs a finalizer function")
    collect()
    let id = fin_next
    fin_next += 1
    fins[id] = fn
    obj.guard = _ffi.gc_guard(id, addr(obj))
    return obj

export func collect():
    let q = _ffi.gc_pending()
    let n = 0
    for i in range(0, len(q), 2):
        let id = q[i]
        if has(fins, id):
            let f = fins[id]
            fins[id] = nil
            f(q[i + 1])
            n += 1
    return n

# memcpy / memset on raw addresses (Arr, Struct, buffers or integers), and errno
# ffi.copy(dst, src, n): memmove; ffi.copy(dst, "text") copies the string and a NUL, ffi.copy(dst, "text", n) its first n bytes
export func copy(dst, src, n = nil):
    if type(src) == "string":
        let m = len(src) if n == nil or n > len(src) else n
        let d = addr(dst)
        _ffi.copy_in(d, src if m == len(src) else src.slice(0, m))
        if n == nil:
            _ffi.poke(d + m, "u8", 0)
        return nil
    if n == nil:
        throw error("TypeError", "ffi.copy needs a length when the source is not a string")
    _ffi.copy(addr(dst), addr(src), n)

export func fill(dst, byte, n):
    _ffi.fill(addr(dst), byte, n)

export func errno():
    return _ffi.errno()

export func set_errno(v):
    _ffi.set_errno(v)

export func abi():
    return _ffi.abi()

# the host: ffi.os ("linux", "windows", "macos" ...) and ffi.arch ("x64" / "arm64", LuaJIT's names)
export const os = sys.platform
export const arch = "arm64" if _ffi.abi() == "aarch64" else ("x64" if _ffi.abi() == "x86_64" else _ffi.abi())

# ffi.metatype("struct Point", {__index: {len: p => ...}, __add: (a, b) => ..., __tostring: p => ..., __len: p => ..., __newindex: (p, k, v) => ...})
# gives every Struct of that type methods (p.len()), operators and hooks. `__index` is a table of methods or a function(p, key).
export func metatype(text, mt):
    if type(text) == "instance":
        text = text.text
    let dc = type_of(text)
    if dc.d.st == nil or dc.d.ptr > 0 or dc.arr > 0:
        throw error("TypeError", "ffi.metatype needs a struct or union type")
    dc.d.st["meta"] = mt
    return typeof(text)

# convert to a number (ints and floats pass through; a pointer or view gives its address)
export func tonumber(x):
    if type(x) == "int" or type(x) == "float":
        return x
    if type(x) == "nil":
        return nil
    return addr(x)

# ---- calling -------------------------------------------------------------------------
export class Callback:
    let a = 0
    func init(self, a):
        self.a = a
    func addr(self):
        return self.a
    func release(self):
        if self.a != 0:
            _ffi.release_callback(self.a)
            live[to_string(self.a)] = nil
            self.a = 0

# Sprint function -> C function pointer. ffi.callback("int(const void*, const void*)", fn)
export func callback(decl, fn):
    let pr = proto_from(decl)
    let f = cb_wrap(fn, pr)
    let a = _ffi.callback(f, pr.csig)
    live[to_string(a)] = f
    return Callback(a)

# A callback taking structs by value gets struct views (copies of the bytes C passed); one returning a struct returns a struct (or a table of its fields).
func cb_wrap(fn, pr):
    let any = pr.ret_val != nil
    for t in pr.argst:
        if t != nil:
            any = true
    if not any:
        return fn
    let argst = pr.argst
    let rv = pr.ret_val
    func conv(a):
        for i in range(len(a)):
            if argst[i] != nil:
                let b = alloc_view(argst[i].size)
                _ffi.copy_in(b.ptr(), a[i])
                a[i] = Struct(argst[i], b.ptr(), b)
        return a
    func out(r):
        if rv == nil:
            return r
        if type(r) == "table":
            let b = alloc_view(rv.size)
            let st = Struct(rv, b.ptr(), b)
            for k, v in r:
                st.set(k, v)
            r = st
        if type(r) != "instance":
            throw error("TypeError", "callback must return a struct")
        return _ffi.string_at(r.addr(), rv.size)
    let n = len(argst)
    func w0():
        return out(fn())
    func w1(x0):
        let a = conv([x0])
        return out(fn(a[0]))
    func w2(x0, x1):
        let a = conv([x0, x1])
        return out(fn(a[0], a[1]))
    func w3(x0, x1, x2):
        let a = conv([x0, x1, x2])
        return out(fn(a[0], a[1], a[2]))
    func w4(x0, x1, x2, x3):
        let a = conv([x0, x1, x2, x3])
        return out(fn(a[0], a[1], a[2], a[3]))
    if n == 0:
        return w0
    if n == 1:
        return w1
    if n == 2:
        return w2
    if n == 3:
        return w3
    if n == 4:
        return w4
    throw error("ValueError", "callbacks with structs by value take at most 4 parameters")

func _plain(pr):
    if pr.variadic or pr.sret or pr.ret_st != nil or pr.ret_val != nil:
        return false
    for i in range(len(pr.args)):
        if pr.byval[i] or pr.fnp[i] != nil or pr.args[i] == "p" or pr.args[i] == "s":
            return false
    return true

func make_fn(address, pr):
    let sig = pr.sig
    let name = pr.name
    let fnp = pr.fnp
    let ret_st = pr.ret_st
    let ret_val = pr.ret_val
    let sret = pr.sret
    let byval = pr.byval
    let nfixed = len(pr.args)
    # Plain scalar signatures (no pointers, structs, callbacks or varargs) need no Sprint-side argument conversion:
    # call the prepared native function directly (signature parsed once, no wrapper frame or argument array).
    if _plain(pr):
        return _ffi.prep(address, sig)
    func call(...args):
        let conv = []
        let temps = []
        let held = []
        for i in range(len(args)):
            let a = args[i]
            let t = type(a)
            if i < nfixed and byval[i] and t != "instance":
                throw error("TypeError", "argument " .. to_string(i + 1) .. " of " .. name .. " is a struct passed by value: pass an ffi.new(...) struct")
            if t == "instance" or t == "native":
                a = addr(a)
            elif t == "function" and i < nfixed and fnp[i] != nil:
                let w = cb_wrap(a, fnp[i])
                held.append(w)          # C knows it by its slot only: it must stay reachable from here during the call
                let cb = _ffi.callback(w, fnp[i].csig)
                temps.append(cb)
                a = cb
            conv.append(a)
        defer release_all(temps)
        if ret_val != nil:
            let b = alloc_view(ret_val.size)
            if sret:
                conv.insert(0, b.ptr())
                _ffi.call(address, sig, conv)
            else:
                _ffi.copy_in(b.ptr(), _ffi.call(address, sig, conv))
            return Struct(ret_val, b.ptr(), b)
        let r = _ffi.call(address, sig, conv)
        if ret_st != nil:
            return nil if r == 0 else Struct(ret_st, r, nil)
        return r
    return call

func release_all(temps):
    for a in temps:
        _ffi.release_callback(a)

# machine code of the host ISA as a C-ABI function: ffi.asm([0x48, 0x89, 0xf8, 0xc3], "int64_t(int64_t)").
# Needs --allow-asm (separate from --allow-ffi; never with --deterministic). See docs/design/ffi-v2.md.
export func asm(code, decl):
    return _ffi.asm(code, proto_from(decl).sig)

# function from a raw address: ffi.fn_at(p, "int(int, int)")
export func fn_at(address, decl):
    return make_fn(addr(address), proto_from(decl))

export class Lib:
    let h = nil
    func init(self, h):
        self.h = h
    func addr(self, name):
        return _ffi.sym(self.h, name)
    # function `name`: its prototype comes from ffi.cdef, or from `decl` ("double sqrt(double)")
    func fn(self, name, decl = nil):
        let pr = nil
        if decl != nil:
            pr = proto_from(decl)
        elif has(protos, name):
            pr = protos[name]
        else:
            throw error("NameError", "no prototype for '" .. name .. "': call ffi.cdef first or pass a declaration")
        return make_fn(_ffi.sym(self.h, name), pr)
    # a global variable as a view: lib.var("environ", "char*") / lib.var("tbl", "int[8]") / lib.var("cfg", "struct Config")
    func var(self, name, text):
        return view_of(text, _ffi.sym(self.h, name))
    # table of functions: lib.bind(["sqrt", "pow"]).sqrt(2.0)
    func bind(self, names):
        let t = {}
        for n in names:
            t[n] = self.fn(n)
        return t

# Open a shared library (nil = the running program, which already links libc and libm).
export func open(name = nil):
    return Lib(_ffi.open(name))

# the namespace of a library's functions, variables and constants: ffi.C.sqrt(2.0) (the running program) / ffi.load("z").crc32(...)
# Functions need a prototype from ffi.cdef; enum constants are found too.
export class Namespace:
    let lib = nil
    let cache = nil
    let opened = false
    func init(self, lib):
        self.lib = lib
        self.cache = {}
        self.opened = lib != nil
    func handle(self):
        if not self.opened:
            self.lib = open(nil)
            self.opened = true
        return self.lib
    func __get(self, name):
        if has(self.cache, name):
            return self.cache[name]
        if has(consts, name):
            return consts[name]
        let f = self.handle().fn(name)
        self.cache[name] = f
        return f
    # a global variable of the library as a view
    func var(self, name, text):
        return self.handle().var(name, text)
    func addr(self, name):
        return self.handle().addr(name)

export const C = Namespace(nil)

# ffi.load("m") / ffi.load("libz.so.1") / ffi.load("/path/lib.so"): open a library by short or full name -> Namespace
export func load(name):
    let cands = [name]
    if name.find("/") < 0 and name.find(".so") < 0 and name.find(".dll") < 0 and name.find(".dylib") < 0:
        if os == "windows":
            cands = [name .. ".dll", "lib" .. name .. ".dll"]
        elif os == "macos":
            cands = ["lib" .. name .. ".dylib", name]
        else:
            cands = ["lib" .. name .. ".so", "lib" .. name .. ".so.6", "lib" .. name .. ".so.1", "lib" .. name .. ".so.2", name]
    let last = nil
    for c in cands:
        try:
            return Namespace(open(c))
        catch e:
            last = e
    throw last

# the interpreter reads and writes numeric elements and fields of these views natively (see lib_ffi.c)
_ffi.register_views(Arr, Struct, Ptr, StructArr)
