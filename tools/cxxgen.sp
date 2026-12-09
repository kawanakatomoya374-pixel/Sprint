# cxxgen.sp: binds a C++ API to Sprint. Reads C++ headers and writes
#   NAME_wrap.cpp   extern "C" wrappers (constructors, methods, statics, free functions, std::string / reference / exception marshalling)
#   NAME.sp         a Sprint module: one class per C++ class, functions, enums, C++ exceptions as CxxError
#
#   sprint run --allow-read=. --allow-write=. tools/cxxgen.sp --module geo --lib build/libgeo.so --out build HEADER...
#   c++ -std=c++17 -shared -fPIC -o build/libgeo.so build/geo_wrap.cpp YOUR_SOURCES.cpp
#
# Handled: namespaces, classes / structs with public constructors, methods (const, virtual, overloaded, static, default arguments),
# single inheritance (the derived class gets the base's methods), enums, free functions. Argument / result types: integers, float, double,
# bool, enums, const char *, std::string, numeric pointers, void *, classes (by pointer, reference or value). Not handled (skipped with a
# warning): templates, operators, std::vector / std::map and other library types, multiple inheritance, private members.
import fs
import sys

const PRIM = {"void": ["void", "void"], "bool": ["int32_t", "bool"], "char": ["int8_t", "int"], "signed char": ["int8_t", "int"],
              "unsigned char": ["uint8_t", "int"], "short": ["int16_t", "int"], "unsigned short": ["uint16_t", "int"], "int": ["int32_t", "int"],
              "unsigned": ["uint32_t", "int"], "unsigned int": ["uint32_t", "int"], "long": ["int64_t", "int"], "unsigned long": ["uint64_t", "int"],
              "long long": ["int64_t", "int"], "unsigned long long": ["uint64_t", "int"], "int8_t": ["int8_t", "int"], "uint8_t": ["uint8_t", "int"],
              "int16_t": ["int16_t", "int"], "uint16_t": ["uint16_t", "int"], "int32_t": ["int32_t", "int"], "uint32_t": ["uint32_t", "int"],
              "int64_t": ["int64_t", "int"], "uint64_t": ["uint64_t", "int"], "size_t": ["uint64_t", "int"], "ssize_t": ["int64_t", "int"],
              "ptrdiff_t": ["int64_t", "int"], "intptr_t": ["int64_t", "int"], "uintptr_t": ["uint64_t", "int"], "float": ["float", "float"],
              "double": ["double", "float"], "std::size_t": ["uint64_t", "int"], "std::int8_t": ["int8_t", "int"], "std::uint8_t": ["uint8_t", "int"],
              "std::int16_t": ["int16_t", "int"], "std::uint16_t": ["uint16_t", "int"], "std::int32_t": ["int32_t", "int"],
              "std::uint32_t": ["uint32_t", "int"], "std::int64_t": ["int64_t", "int"], "std::uint64_t": ["uint64_t", "int"]}
const SKIP_WORDS = ["static", "virtual", "inline", "explicit", "constexpr", "friend", "extern", "mutable", "typename", "volatile", "register"]
const QUALS = ["const", "noexcept", "override", "final", "volatile"]

func rfind_str(s, sub):
    let k = len(s) - len(sub)
    while k >= 0:
        if s.slice(k, k + len(sub)) == sub:
            return k
        k -= 1
    return -1

func warn(msg):
    print("cxxgen: warning: " .. msg)

func is_id_start(c):
    return (c >= 65 and c <= 90) or (c >= 97 and c <= 122) or c == 95

func is_digit(c):
    return c >= 48 and c <= 57

func is_idc(c):
    return is_id_start(c) or is_digit(c)

# ---- tokens ------------------------------------------------------------------------------------------------
func tokenize(src):
    let toks = []
    let i = 0
    let n = len(src)
    while i < n:
        let c = src[i]
        let d = src[i + 1] if i + 1 < n else 0
        if c == 32 or c == 9 or c == 10 or c == 13:
            i += 1
        elif c == 47 and d == 47:
            while i < n and src[i] != 10:
                i += 1
        elif c == 47 and d == 42:
            i += 2
            while i + 1 < n and not (src[i] == 42 and src[i + 1] == 47):
                i += 1
            i += 2
        elif c == 35:
            while i < n and src[i] != 10:
                if src[i] == 92 and i + 1 < n:
                    i += 1
                i += 1
        elif is_id_start(c):
            let j = i
            while j < n and is_idc(src[j]):
                j += 1
            toks.append(src.slice(i, j))
            i = j
        elif is_digit(c) or (c == 46 and is_digit(d)):
            let j = i
            while j < n and (is_idc(src[j]) or src[j] == 46 or ((src[j] == 43 or src[j] == 45) and (src[j - 1] == 101 or src[j - 1] == 69) and not (src[i] == 48 and i + 1 < n and src[i + 1] == 120))):
                j += 1
            toks.append(src.slice(i, j))
            i = j
        elif c == 34 or c == 39:
            let j = i + 1
            while j < n and src[j] != c:
                if src[j] == 92:
                    j += 1
                j += 1
            toks.append(src.slice(i, j + 1))
            i = j + 1
        elif c == 58 and d == 58:
            toks.append("::")
            i += 2
        elif c == 45 and d == 62:
            toks.append("->")
            i += 2
        elif c == 38 and d == 38:
            toks.append("&&")
            i += 2
        else:
            toks.append(src.slice(i, i + 1))
            i += 1
    return toks

# ---- token cleanup: attributes, export macros -------------------------------------------------------------
let ALIASES = {}   # using X = ...; / typedef ... X;  (name -> tokens)
let CONSTS = {}    # integer constants known so far (enum values, constexpr variables)
let INSTS = []     # --inst specs
let STRIP = []     # extra macro names to drop (--strip)

func is_strip_macro(tk):
    if STRIP.contains(tk):
        return true
    if len(tk) < 4 or not (tk[0] >= 65 and tk[0] <= 90):
        return false
    for suf in ["_API", "_EXPORT", "_EXPORTS", "_DLL", "_PUBLIC", "_LOCAL", "_DEPRECATED", "_NOEXCEPT", "_CONSTEXPR", "_INLINE", "_FORCEINLINE"]:
        if tk.ends_with(suf):
            return true
    return tk == "API" or tk == "EXPORT"

func skip_parens(toks, i):
    # toks[i] is "(": the index after its match
    let d = 0
    while i < len(toks):
        if toks[i] == "(":
            d += 1
        elif toks[i] == ")":
            d -= 1
            if d == 0:
                return i + 1
        i += 1
    return i

func clean_tokens(toks):
    let out = []
    let i = 0
    while i < len(toks):
        let tk = toks[i]
        let nx = toks[i + 1] if i + 1 < len(toks) else ""
        if tk == "[" and nx == "[":
            i += 2
            while i + 1 < len(toks) and not (toks[i] == "]" and toks[i + 1] == "]"):
                i += 1
            i += 2
        elif (tk == "__attribute__" or tk == "alignas" or tk == "__declspec" or tk == "_Alignas" or tk == "__asm__") and nx == "(":
            i = skip_parens(toks, i + 1)
        elif is_strip_macro(tk):
            i += 1
            if i < len(toks) and toks[i] == "(":
                i = skip_parens(toks, i)
        else:
            out.append(tk)
            i += 1
    return out

func expand_aliases(toks):
    let cur = toks
    for rounds in range(4):
        let out = []
        let hit = false
        for k in range(len(cur)):
            let tk = cur[k]
            if has(ALIASES, tk) and not (k > 0 and cur[k - 1] == "::"):
                for x in ALIASES[tk]:
                    out.append(x)
                hit = true
            else:
                out.append(tk)
        cur = out
        if not hit:
            break
    return cur

func record_alias(d):
    if len(d) >= 4 and d[0] == "using" and d[2] == "=":
        ALIASES[d[1]] = d.slice(3, len(d))
    elif len(d) >= 3 and d[0] == "typedef" and not d.contains("(") and not d.contains("{"):
        ALIASES[d[len(d) - 1]] = d.slice(1, len(d) - 1)

# integer constant expressions: literals, enum names, + - * / % << >> & | ^ ~ ( )
func int_lit(tk):
    let t = tk
    while len(t) > 1 and (t.ends_with("u") or t.ends_with("U") or t.ends_with("l") or t.ends_with("L")):
        t = t.slice(0, len(t) - 1)
    if t.starts_with("0x") or t.starts_with("0X"):
        let v = 0
        for k in range(2, len(t)):
            let c = t[k]
            let d = c - 48 if c <= 57 else (c - 87 if c >= 97 else c - 55)
            if d < 0 or d > 15:
                return nil
            v = v * 16 + d
        return v
    if t.contains(".") or t.contains("e") or t.contains("E"):
        return nil
    for k in range(len(t)):
        if not is_digit(t[k]):
            return nil
    return to_int(t)

func ev_peek(st):
    return st.t[st.i] if st.i < len(st.t) else ""

func ev_primary(st):
    let tk = ev_peek(st)
    if tk == "(":
        st.i += 1
        let v = ev_bin(st, 0)
        if ev_peek(st) == ")":
            st.i += 1
        return v
    if tk == "-" or tk == "+" or tk == "~":
        st.i += 1
        let v = ev_primary(st)
        if v == nil:
            return nil
        return (0 - v) if tk == "-" else (v if tk == "+" else (0 - v) - 1)
    if tk == "":
        return nil
    if is_digit(tk[0]):
        st.i += 1
        return int_lit(tk)
    if tk[0] == 39 and len(tk) >= 3:
        st.i += 1
        return tk[1]
    if is_id_start(tk[0]):
        let name = tk
        st.i += 1
        while ev_peek(st) == "::":
            name = st.t[st.i + 1] if st.i + 1 < len(st.t) else name
            st.i += 2
        if has(st.env, name):
            return st.env[name]
        if has(CONSTS, name):
            return CONSTS[name]
        return nil
    return nil

const EV_LEVELS = [["|"], ["^"], ["&"], ["<<", ">>"], ["+", "-"], ["*", "/", "%"]]

# the operator at the cursor on this level: "<<" and ">>" are two tokens
func ev_op(st, ops):
    let tk = ev_peek(st)
    let nx = st.t[st.i + 1] if st.i + 1 < len(st.t) else ""
    if (tk == "<" and nx == "<") or (tk == ">" and nx == ">"):
        let o = tk .. nx
        if ops.contains(o):
            return o
        return nil
    if ops.contains(tk):
        return tk
    return nil

func ev_bin(st, lvl):
    if lvl >= len(EV_LEVELS):
        return ev_primary(st)
    let l = ev_bin(st, lvl + 1)
    while true:
        let o = ev_op(st, EV_LEVELS[lvl])
        if o == nil:
            return l
        st.i += len(o)
        let r = ev_bin(st, lvl + 1)
        if l == nil or r == nil:
            l = nil
            continue
        if o == "|":
            l = l | r
        elif o == "^":
            l = l ^ r
        elif o == "&":
            l = l & r
        elif o == "<<":
            l = l << r
        elif o == ">>":
            l = l >> r
        elif o == "+":
            l = l + r
        elif o == "-":
            l = l - r
        elif o == "*":
            l = l * r
        elif o == "/":
            l = nil if r == 0 else l // r
        else:
            l = nil if r == 0 else l % r

func eval_const(toks, env):
    if len(toks) == 0:
        return nil
    let st = {t: toks, i: 0, env: env}
    let v = ev_bin(st, 0)
    if st.i < len(toks):
        return nil
    return v

# ---- parser state ------------------------------------------------------------------------------------------
class Model:
    let classes = []
    let funcs = []
    let enums = []
    let consts = []
    let tmpls = []      # class / function templates: {name, params, toks, ns, is_class}
    let usings = []     # C++ aliases for the class instantiations
    let instmap = {}    # "Name<args>" (no spaces) -> the alias class name
    func init(self):
        self.tmpls = []
        self.usings = []
        self.instmap = {}
        self.classes = []
        self.funcs = []
        self.enums = []
        self.consts = []

class P:
    let t = []
    let i = 0
    let m = nil
    let ns = []
    func init(self, toks, m):
        self.t = toks
        self.i = 0
        self.m = m
        self.ns = []
    func more(self):
        return self.i < len(self.t)
    func peek(self, k = 0):
        return self.t[self.i + k] if self.i + k < len(self.t) else ""

func qual(ns, name):
    if len(ns) == 0:
        return name
    return ns.join("::") .. "::" .. name

# skips a balanced {...} starting at the `{` at p.i
func skip_braces(p):
    let depth = 0
    while p.more():
        let tk = p.t[p.i]
        p.i += 1
        if tk == "{":
            depth += 1
        elif tk == "}":
            depth -= 1
            if depth == 0:
                return
    return

# the tokens of one declaration up to its `;` or its body; consumes the terminator (a body is skipped)
func read_decl(p):
    let toks = []
    let pd = 0
    let seen_close = false
    while p.more():
        let tk = p.peek()
        if tk == "(":
            pd += 1
        elif tk == ")":
            pd -= 1
            if pd == 0:
                seen_close = true
        if pd == 0 and tk == ";":
            p.i += 1
            return toks
        if pd == 0 and tk == "{":
            if seen_close:
                skip_braces(p)
                if p.peek() == ";":
                    p.i += 1
                return toks
            # an initializer `= { ... }` or a data member: skip it
            skip_braces(p)
            continue
        if pd == 0 and tk == "}":
            return toks
        toks.append(tk)
        p.i += 1
    return toks

# ---- types -------------------------------------------------------------------------------------------------
# {base, ptr, ref, const, raw}
func parse_type(toks):
    let base = []
    let ptr = 0
    let ref = 0
    let is_const = false
    let angle = 0
    for tk in toks:
        if angle > 0:
            base.append(tk)
            if tk == "<":
                angle += 1
            elif tk == ">":
                angle -= 1
            continue
        if tk == "const":
            is_const = true
        elif tk == "*":
            ptr += 1
        elif tk == "&":
            ref = 1
        elif tk == "&&":
            ref = 2
        elif tk == "struct" or tk == "class" or tk == "enum" or tk == "volatile" or tk == "typename":
            pass
        elif tk == "<":
            angle += 1
            base.append(tk)
        else:
            base.append(tk)
    let b = base.join(" ")
    b = b.replace(" :: ", "::").replace(":: ", "::").replace(" ::", "::")
    return {base: b, ptr: ptr, ref: ref, const: is_const, raw: toks.join(" ")}

# parameter tokens -> {type, name, def}
func parse_param(toks0):
    let toks = expand_aliases(toks0)
    let def = nil
    let k = 0
    while k < len(toks) and toks[k] != "=":
        k += 1
    let head = toks.slice(0, k)
    if k < len(toks):
        def = toks.slice(k + 1, len(toks)).join(" ")
    let name = ""
    if len(head) >= 2:
        let last = head[len(head) - 1]
        let prev = head[len(head) - 2]
        if is_id_start(last[0]) and prev != "::" and not has(PRIM, last) and last != "const" and last != "long" and last != "short" and last != "unsigned" and last != "signed":
            name = last
            head = head.slice(0, len(head) - 1)
    return {type: parse_type(head), name: name, def: def}

func split_params(toks):
    let out = []
    let cur = []
    let depth = 0
    for tk in toks:
        if tk == "(" or tk == "<" or tk == "[":
            depth += 1
        elif tk == ")" or tk == ">" or tk == "]":
            depth -= 1
        if tk == "," and depth == 0:
            out.append(cur)
            cur = []
        else:
            cur.append(tk)
    if len(cur) > 0:
        out.append(cur)
    return out

# a function declaration: {name, ret, params, const, static, virtual, pure, ctor, dtor} or nil (not a function we handle)
func parse_func(toks, cname):
    let p0 = 0
    while p0 < len(toks) and toks[p0] != "(":
        p0 += 1
    let callop = false
    if p0 > 0 and p0 + 2 < len(toks) and toks[p0 - 1] == "operator" and toks[p0 + 1] == ")" and toks[p0 + 2] == "(":
        callop = true
        p0 += 2
    if p0 == 0 or p0 >= len(toks):
        return nil
    let before = toks.slice(0, p0)
    let name = before[len(before) - 1]
    let opsym = nil
    let oi = -1
    for k in range(len(before)):
        if before[k] == "operator":
            oi = k
    if oi >= 0:
        opsym = before.slice(oi + 1, len(before)).join("")
        if callop:
            opsym = "()"
        before = before.slice(0, oi + 1)
        name = "operator"
    if before.contains("template") or before.contains("friend") or before.contains("using") or before.contains("typedef"):
        return nil
    let f = {name: name, ret: nil, params: [], const: false, static: before.contains("static"), virtual: before.contains("virtual"), pure: false, ctor: false, dtor: false, deleted: false, ns: "", cxx: nil, hook: nil, field: nil}
    if before.contains("~"):
        f.dtor = true
        return f
    let ret0 = []
    for k in range(len(before) - 1):
        if not SKIP_WORDS.contains(before[k]):
            ret0.append(before[k])
    let ret = expand_aliases(ret0)
    if cname != nil and name == cname and len(ret) == 0:
        f.ctor = true
    else:
        f.ret = parse_type(ret)
    let depth = 0
    let q = p0
    let inner = []
    while q < len(toks):
        let tk = toks[q]
        if tk == "(":
            depth += 1
            if depth > 1:
                inner.append(tk)
        elif tk == ")":
            depth -= 1
            if depth == 0:
                break
            inner.append(tk)
        else:
            inner.append(tk)
        q += 1
    if not (len(inner) == 1 and inner[0] == "void"):
        for ps in split_params(inner):
            f.params.append(parse_param(ps))
    if opsym != nil:
        const OPS = {"+": "add", "-": "sub", "*": "mul", "/": "div", "%": "mod", "==": "eq", "!=": "ne", "<": "lt", ">": "gt", "<=": "le", ">=": "ge", "[]": "at", "()": "call", "&": "and", "|": "or", "^": "xor", "<<": "shl", ">>": "shr", "=": "assign", "+=": "iadd", "-=": "isub", "*=": "imul", "/=": "idiv"}
        if not has(OPS, opsym) or f.ctor:
            return nil
        if opsym != "()" and len(f.params) > 1:
            return nil
        let on = OPS[opsym]
        if len(f.params) == 0:
            if opsym != "-":
                return nil
            on = "neg"
        f.cxx = "operator" .. opsym
        f.name = "op_" .. on
        if len(f.params) == 1 and (on == "add" or on == "sub" or on == "mul" or on == "div" or on == "mod"):
            f.hook = "__" .. on
        elif len(f.params) == 1 and on == "at":
            f.hook = "__index"
    let rest = toks.slice(q + 1, len(toks))
    for tk in rest:
        if tk == "const":
            f.const = true
    f.pure = rest.contains("=") and rest.contains("0")
    f.deleted = rest.contains("=") and rest.contains("delete")
    return f

# ---- declarations ------------------------------------------------------------------------------------------
func parse_enum(p):
    p.i += 1
    let scoped = false
    if p.peek() == "class" or p.peek() == "struct":
        scoped = true
        p.i += 1
    let name = p.peek()
    p.i += 1
    while p.more() and p.peek() != "{" and p.peek() != ";":
        p.i += 1
    if p.peek() == ";":
        p.i += 1
        return
    p.i += 1
    let vals = []
    let nextv = 0
    while p.more() and p.peek() != "}":
        let nm = p.peek()
        p.i += 1
        let v = nextv
        if p.peek() == "=":
            p.i += 1
            let e = []
            while p.more() and p.peek() != "," and p.peek() != "}":
                e.append(p.peek())
                p.i += 1
            let env = {}
            for pr in vals:
                env[pr[0]] = pr[1]
            v = eval_const(e, env)
            if v == nil:
                warn("enum " .. name .. "::" .. nm .. " has a value that is not a constant expression (`" .. e.join(" ") .. "`): skipped")
        if v != nil:
            vals.append([nm, v])
            CONSTS[nm] = v
            nextv = v + 1
        if p.peek() == ",":
            p.i += 1
    if p.peek() == "}":
        p.i += 1
    if p.peek() == ";":
        p.i += 1
    p.m.enums.append({name: name, qname: qual(p.ns, name), ns: p.ns.join("::"), scoped: scoped, values: vals})

# public data members: `double x = 0, y;` -> cls.fields
func parse_fields(cls, d):
    if d.contains("static") or d.contains("[") or d.contains(":") or d.contains("friend") or d.contains("enum") or d.contains("operator") or d.contains("template"):
        return
    let is_const = d.contains("const") and not d.contains("*")
    let segs = split_params(d)
    if len(segs) == 0:
        return
    let first = segs[0]
    let k = 0
    while k < len(first) and first[k] != "=":
        k += 1
    let head = first.slice(0, k)
    let ty = []
    for tk in head.slice(0, len(head) - 1):
        if not SKIP_WORDS.contains(tk):
            ty.append(tk)
    if len(head) < 2 or len(ty) == 0:
        return
    let tt = parse_type(expand_aliases(ty))
    cls.fields.append({name: head[len(head) - 1], type: tt, const: is_const})
    for q in range(1, len(segs)):
        let sg = segs[q]
        if len(sg) > 0 and is_id_start(sg[0][0]):
            cls.fields.append({name: sg[0], type: tt, const: is_const})

func parse_class(p, is_struct):
    p.i += 1
    let name = p.peek()
    p.i += 1
    let bases = []
    if p.peek() == "final":
        p.i += 1
    if p.peek() == ":":
        p.i += 1
        while p.more() and p.peek() != "{":
            let tk = p.peek()
            if tk != "public" and tk != "private" and tk != "protected" and tk != "virtual" and tk != ",":
                let bn = [tk]
                p.i += 1
                while p.peek() == "::":
                    bn.append("::")
                    bn.append(p.peek(1))
                    p.i += 2
                bases.append(bn.join(""))
                continue
            p.i += 1
    if p.peek() == ";":
        p.i += 1
        return
    if p.peek() != "{":
        read_decl(p)
        return
    p.i += 1
    let cls = {name: name, qname: qual(p.ns, name), ns: p.ns.join("::"), bases: bases, ctors: [], methods: [], fields: [], abstract: false, pub: is_struct, has_dtor: false}
    p.m.classes.append(cls)
    p.ns.append(name)
    while p.more() and p.peek() != "}":
        let tk = p.peek()
        if (tk == "public" or tk == "private" or tk == "protected") and p.peek(1) == ":":
            cls.pub = tk == "public"
            p.i += 2
            continue
        if tk == "class" or tk == "struct" or tk == "union":
            let save = p.i
            parse_class(p, tk == "struct")
            continue
        if tk == "enum":
            parse_enum(p)
            continue
        if tk == "template":
            while p.more() and p.peek() != ">":
                p.i += 1
            p.i += 1
            read_decl(p)
            continue
        let d = read_decl(p)
        if len(d) > 0 and (d[0] == "using" or d[0] == "typedef"):
            record_alias(d)
            continue
        if not cls.pub or len(d) == 0:
            continue
        if not d.contains("("):
            parse_fields(cls, d)
            continue
        let f = parse_func(d, name)
        if f == nil:
            continue
        if f.dtor:
            cls.has_dtor = true
            continue
        if f.deleted:
            continue
        if f.pure:
            cls.abstract = true
        if f.ctor:
            cls.ctors.append(f)
        else:
            cls.methods.append(f)
    if p.peek() == "}":
        p.i += 1
    if p.peek() == ";":
        p.i += 1
    p.ns.pop()

func parse_top(p):
    while p.more():
        if p.peek() == "}":
            p.i += 1
        else:
            parse_scope_item_ns(p)

func parse_scope(p):
    while p.more() and p.peek() != "}":
        parse_scope_item_ns(p)
    if p.peek() == "}":
        p.i += 1

func parse_scope_item_ns(p):
    let tk = p.peek()
    if tk == "inline" and p.peek(1) == "namespace":
        p.i += 1
        tk = "namespace"
    if tk == "namespace":
        p.i += 1
        let nm = []
        while p.more() and p.peek() != "{" and p.peek() != ";" and p.peek() != "=":
            if p.peek() != "::":
                nm.append(p.peek())
            p.i += 1
        if p.peek() == "{":
            if len(nm) == 0:   # an anonymous namespace is internal
                skip_braces(p)
                return
            p.i += 1
            for x in nm:
                p.ns.append(x)
            parse_scope(p)
            for x in nm:
                p.ns.pop()
        else:
            let d = read_decl(p)
        return
    if tk == "extern" and (p.peek(1) == "\"C\"" or p.peek(1) == "\"C++\""):
        p.i += 2
        if p.peek() == "{":
            p.i += 1
            parse_scope(p)
        else:
            parse_scope_item_ns(p)
        return
    parse_scope_item(p)

func record_const(p, d):
    let k = 0
    while k < len(d) and d[k] != "=":
        k += 1
    if k == 0 or k >= len(d) or not (d.contains("const") or d.contains("constexpr")):
        return
    let name = d[k - 1]
    let v = eval_const(d.slice(k + 1, len(d)), {})
    if v != nil:
        CONSTS[name] = v
        p.m.consts.append({name: name, value: to_string(v)})
        return
    if k + 2 == len(d) and d[k + 1].contains(".") and is_digit(d[k + 1][0]):
        let t = d[k + 1]
        if t.ends_with("f") or t.ends_with("F"):
            t = t.slice(0, len(t) - 1)
        p.m.consts.append({name: name, value: t})

func parse_scope_item(p):
    let tk = p.peek()
    if tk == "class" or tk == "struct":
        parse_class(p, tk == "struct")
    elif tk == "enum":
        parse_enum(p)
    elif tk == "template":
        parse_template(p)
    elif tk == "using" or tk == "typedef":
        record_alias(read_decl(p))
    else:
        let d = read_decl(p)
        if len(d) == 0:
            if p.more() and p.peek() == ";":
                p.i += 1
            return
        if not d.contains("(") and d.contains("="):
            record_const(p, d)
            return
        let f = parse_func(d, nil)
        if f != nil and not f.dtor:
            f.ns = p.ns.join("::")
            p.m.funcs.append(f)

# `template <params> declaration` at namespace scope: kept as tokens until --inst asks for an instantiation
func parse_template(p):
    p.i += 1
    if p.peek() != "<":
        read_decl(p)
        return
    let depth = 0
    let hdr = []
    while p.more():
        let tk = p.peek()
        p.i += 1
        if tk == "<":
            depth += 1
            if depth == 1:
                continue
        elif tk == ">":
            depth -= 1
            if depth == 0:
                break
        hdr.append(tk)
    let params = []
    let pdefs = []
    let variadic = false
    for ps in split_params(hdr):
        let k = 0
        while k < len(ps) and ps[k] != "=":
            k += 1
        let head = ps.slice(0, k)
        if head.contains("..."):
            variadic = true
        if len(head) > 0:
            params.append(head[len(head) - 1])
            pdefs.append(ps.slice(k + 1, len(ps)).join(" ") if k < len(ps) else nil)
    if p.peek() == "template":
        read_decl(p)
        return
    let i0 = p.i
    let isc = p.peek() == "class" or p.peek() == "struct"
    let d = read_decl(p)
    if variadic:
        warn("variadic template is not supported: skipped")
        return
    let name = nil
    let toks = d
    if isc:
        toks = p.t.slice(i0, p.i)
        name = toks[1]
    else:
        let q = 0
        while q < len(d) and d[q] != "(":
            q += 1
        if q > 0:
            name = d[q - 1]
    if name != nil:
        p.m.tmpls.append({name: name, params: params, defs: pdefs, toks: toks, ns: p.ns.join("::"), is_class: isc})

func subst_tokens(toks, params, args):
    let out = []
    for tk in toks:
        let hit = -1
        for q in range(len(params)):
            if params[q] == tk:
                hit = q
        if hit >= 0 and hit < len(args):
            for a in args[hit]:
                out.append(a)
        else:
            out.append(tk)
    return out

func mangle(s):
    let r = ""
    for ci in range(len(s)):
        let ch = s.slice(ci, ci + 1)
        let cc = s[ci]
        if is_id_start(cc) or is_digit(cc):
            r = r .. ch
        elif ch == "*":
            r = r .. "p"
        elif ch == "&":
            r = r .. "r"
        elif len(r) > 0 and not r.ends_with("_"):
            r = r .. "_"
    while r.ends_with("_"):
        r = r.slice(0, len(r) - 1)
    return r

# --inst "Name<args>[=Alias]": instantiate a class or function template
func instantiate(m, spec):
    let alias = nil
    let eq = spec.find("=", 0)
    if eq >= 0:
        alias = spec.slice(eq + 1, len(spec)).replace(" ", "")
        spec = spec.slice(0, eq)
    let tk = tokenize(spec)
    let lt = 0
    while lt < len(tk) and tk[lt] != "<":
        lt += 1
    if lt >= len(tk):
        warn("--inst " .. spec .. ": expected Name<args>")
        return
    let nm = tk.slice(0, lt).join("")
    let last = nm
    let pos = rfind_str(nm, "::")
    if pos >= 0:
        last = nm.slice(pos + 2, len(nm))
    let gt = len(tk) - 1
    while gt > lt and tk[gt] != ">":
        gt -= 1
    let args = split_params(tk.slice(lt + 1, gt))
    let tm = nil
    let ntm = 0
    for t in m.tmpls:
        if t.name == last and (pos < 0 or qual([t.ns], t.name) == nm) and (tm == nil or t.is_class == tm.is_class or true):
            if tm == nil or len(t.params) == len(args):
                tm = t
    if tm == nil:
        warn("--inst " .. spec .. ": no template named " .. last)
        return
    let argtext = args.map(a => a.join(" ")).join(", ")
    # fill defaulted parameters
    let lst = args.map(a => a.join(" "))
    while len(lst) < len(tm.params) and tm.defs[len(lst)] != nil:
        lst.append(tm.defs[len(lst)])
        args.append(tokenize(tm.defs[len(lst) - 1]))
    argtext = lst.join(", ")
    let full = qual([tm.ns], tm.name) .. "<" .. argtext .. ">"
    let toks = subst_tokens(tm.toks, tm.params, args)
    if tm.is_class:
        if alias == nil:
            alias = tm.name .. "_" .. mangle(argtext)
        let out = []
        for q in range(len(toks)):
            if toks[q] == tm.name and not (q + 1 < len(toks) and toks[q + 1] == "<"):
                out.append(alias)
            else:
                out.append(toks[q])
        let n0 = len(m.classes)
        let p = P(out, m)
        parse_scope_item(p)
        if len(m.classes) == n0:
            warn("--inst " .. spec .. ": the class template could not be parsed")
            return
        m.usings.append("using " .. alias .. " = " .. full .. ";")
        m.instmap[full.replace(" ", "")] = alias
        m.instmap[(tm.name .. "<" .. argtext .. ">").replace(" ", "")] = alias
        let ns2 = lst.slice(0, len(lst))
        while len(ns2) > 0 and tm.defs[len(ns2) - 1] != nil and ns2[len(ns2) - 1] == tm.defs[len(ns2) - 1]:
            ns2.pop()
            m.instmap[(tm.name .. "<" .. ns2.join(", ") .. ">").replace(" ", "")] = alias
            m.instmap[(qual([tm.ns], tm.name) .. "<" .. ns2.join(", ") .. ">").replace(" ", "")] = alias
    else:
        let f = parse_func(toks, nil)
        if f == nil:
            warn("--inst " .. spec .. ": the function template could not be parsed")
            return
        f.ns = tm.ns
        f.cxx = tm.name .. "<" .. argtext .. ">"
        f.name = alias if alias != nil else tm.name .. "_" .. mangle(argtext)
        m.funcs.append(f)

# ---- type resolution ---------------------------------------------------------------------------------------
func find_class(m, name, ns):
    let nn = name.replace(" ", "")
    if has(m.instmap, nn):
        name = m.instmap[nn]
    # an exact qualified name, the name inside the namespace of the use, or a unique last component
    let exact = nil
    let hits = []
    let last = name
    let pos = rfind_str(name, "::")
    if pos >= 0:
        last = name.slice(pos + 2, len(name))
    for c in m.classes:
        if c.qname == name or c.qname == qual([ns], name):
            return c
        if c.name == last:
            hits.append(c)
    if len(hits) == 1:
        return hits[0]
    return nil

func find_enum(m, name, ns):
    let hits = []
    let last = name
    let pos = rfind_str(name, "::")
    if pos >= 0:
        last = name.slice(pos + 2, len(name))
    for e in m.enums:
        if e.qname == name:
            return e
        if e.name == last:
            hits.append(e)
    if len(hits) == 1:
        return hits[0]
    return nil

# std::vector<E> / std::map<K, V>: an element is a number, a bool or a std::string. {k: "vec" | "map", e: elem, kk: key elem, cpp}
func seq_elem(m, toks_text, ns):
    let toks = tokenize(toks_text)
    let t = parse_type(toks)
    if t.ptr != 0 or t.ref != 0:
        return nil
    if t.base == "std::string" or t.base == "string":
        return {kind: "str", cpp: "std::string", ct: "const char *"}
    if t.base == "bool":
        return {kind: "bool", cpp: "bool", ct: "int32_t"}
    if has(PRIM, t.base) and t.base != "void":
        return {kind: "num", cpp: t.base, ct: PRIM[t.base][0]}
    return nil

# a class element: by value or by pointer
func seq_elem_obj(m, toks_text, ns):
    let t = parse_type(tokenize(toks_text))
    if t.ptr > 1 or t.ref != 0:
        return nil
    let c = find_class(m, t.base, ns)
    if c == nil:
        return nil
    return {kind: "obj", cls: c, byptr: t.ptr == 1, cpp: c.qname .. (" *" if t.ptr == 1 else ""), ct: "void *"}

func classify_seq(m, t, is_ret, ns):
    let b = t.base
    let lt = b.find("<", 0)
    if lt < 0 or t.ptr != 0:
        return nil
    let head = b.slice(0, lt).replace(" ", "")
    if head.starts_with("std::"):
        head = head.slice(5, len(head))
    if not is_ret and t.ref == 1 and not t.const:
        return nil
    let inner = tokenize(b.slice(lt + 1, rfind_str(b, ">")))
    let parts = split_params(inner)
    if head == "optional" or head == "pair" or head == "tuple" or head == "variant" or head == "shared_ptr" or head == "unique_ptr":
        return classify_wrap(m, head, parts, t, ns)
    if head == "function":
        return classify_fn(m, inner, t, ns)
    let isset = head == "set" or head == "unordered_set"
    if head != "vector" and head != "map" and head != "unordered_map" and not isset:
        return nil
    let want = 1 if (head == "vector" or isset) else 2
    if len(parts) < want or ((head == "vector" or isset) and len(parts) != 1 and not isset):
        return nil
    let es = []
    for k in range(want):
        let e = seq_elem(m, parts[k].join(" "), ns)
        if e == nil and not (head != "vector" and k == 0):
            e = seq_elem_obj(m, parts[k].join(" "), ns)
        if e == nil:
            return nil
        es.append(e)
    if head == "vector" or isset:
        return {k: "vec", set: isset, e: es[0], own: t.ref == 0, cpp: b.replace(" :: ", "::").replace(" < ", "<").replace(" >", ">").replace(" ,", ","), ctype: "int64_t"}
    let mt = b.replace(" :: ", "::").replace(" < ", "<").replace(" >", ">").replace(" ,", ",")
    return {k: "map", e: es[1], kk: es[0], own: t.ref == 0, cpp: mt, ctype: "int64_t"}

# a scalar element of optional / pair: by value
func wrap_elem(m, toks, ns):
    let text = toks.join(" ")
    let e = seq_elem(m, text, ns)
    if e == nil:
        e = seq_elem_obj(m, text, ns)
        if e != nil and e.byptr:
            return nil
    return e

func classify_wrap(m, head, parts, t, ns):
    let cpp = t.base.replace(" :: ", "::").replace(" < ", "<").replace(" >", ">").replace(" ,", ",")
    if head == "optional" and len(parts) == 1:
        let e = wrap_elem(m, parts[0], ns)
        if e == nil:
            return nil
        return {k: "opt", e: e, cpp: cpp, ctype: "int32_t", own: t.ref == 0}
    if head == "pair" and len(parts) == 2:
        let a = wrap_elem(m, parts[0], ns)
        let b = wrap_elem(m, parts[1], ns)
        if a == nil or b == nil:
            return nil
        return {k: "pair", e: a, e2: b, cpp: cpp, ctype: "int32_t", own: t.ref == 0}
    if head == "variant" and len(parts) >= 2 and len(parts) <= 4:
        let es = []
        for pt in parts:
            let e = wrap_elem(m, pt, ns)
            if e == nil or e.kind == "obj":
                return nil
            es.append(e)
        return {k: "var", es: es, cpp: cpp, ctype: "int32_t", own: true}
    if head == "tuple" and len(parts) >= 2 and len(parts) <= 4:
        let es = []
        for pt in parts:
            let e = wrap_elem(m, pt, ns)
            if e == nil:
                return nil
            es.append(e)
        return {k: "tup", es: es, cpp: cpp, ctype: "int32_t", own: t.ref == 0}
    if (head == "shared_ptr" or head == "unique_ptr") and len(parts) == 1:
        let ty = parse_type(parts[0])
        if ty.ptr != 0 or ty.ref != 0:
            return nil
        let c = find_class(m, ty.base, ns)
        if c == nil:
            return nil
        return {k: "sptr" if head == "shared_ptr" else "uptr", cls: c, cpp: cpp, ctype: "void *"}
    return nil

# the C type and conversions of one callback parameter / result (a restricted set of kinds)
func fn_part(m, t, ns):
    let ci = classify(m, t, ns, false)
    if ci == nil:
        return nil
    if not (ci.k == "int" or ci.k == "float" or ci.k == "bool" or ci.k == "enum" or ci.k == "str" or ci.k == "cstr" or ci.k == "obj" or ci.k == "void"):
        return nil
    ci.text = t.raw.replace(" :: ", "::").replace(" < ", "<").replace(" >", ">").replace(" ,", ",").replace(" & ", "&").replace(" * ", "*").replace(" &", "&").replace(" *", "*")
    return ci

# std::function<R(A...)>
func classify_fn(m, inner, t, ns):
    let k = 0
    while k < len(inner) and inner[k] != "(":
        k += 1
    if k == 0 or k >= len(inner):
        return nil
    let depth = 0
    let q = k
    let argt = []
    while q < len(inner):
        if inner[q] == "(":
            depth += 1
            if depth > 1:
                argt.append(inner[q])
        elif inner[q] == ")":
            depth -= 1
            if depth == 0:
                break
            argt.append(inner[q])
        else:
            argt.append(inner[q])
        q += 1
    let r = fn_part(m, parse_type(expand_aliases(inner.slice(0, k))), ns)
    if r == nil or r.k == "str" or r.k == "cstr" or r.k == "obj":
        return nil
    let args = []
    if not (len(argt) == 1 and argt[0] == "void") and len(argt) > 0:
        for sp in split_params(argt):
            # a parameter may carry a name: drop a trailing identifier that follows another type token
            let pr = parse_param(sp)
            let a = fn_part(m, pr.type, ns)
            if a == nil or a.k == "void":
                return nil
            args.append(a)
    let cpp = t.base.replace(" :: ", "::").replace(" < ", "<").replace(" >", ">").replace(" ,", ",").replace(" ( ", "(").replace(" )", ")").replace("( ", "(")
    return {k: "fn", ret: r, fargs: args, cpp: cpp, ctype: "void *", scoped: t.ref == 1}

func fn_arg_to_c(ci, x):
    if ci.k == "bool":
        return "(" .. x .. " ? 1 : 0)"
    if ci.k == "enum":
        return "static_cast<int32_t>(" .. x .. ")"
    if ci.k == "str":
        return "std::string(" .. x .. ").c_str()"
    if ci.k == "cstr":
        return x
    if ci.k == "obj":
        if ci.how == "ptr":
            return "static_cast<void *>(" .. x .. ")"
        return "static_cast<void *>(const_cast<" .. ci.cls.qname .. " *>(&" .. x .. "))"
    return "static_cast<" .. ci.ctype .. ">(" .. x .. ")"

func scalar_cparam(e, n):
    if e.kind == "num":
        return [e.ct, n]
    if e.kind == "bool":
        return ["int32_t", n]
    if e.kind == "str":
        return ["const char *", n]
    return ["void *", n]

func scalar_cexpr(e, n):
    if e.kind == "num":
        return "static_cast<" .. e.cpp .. ">(" .. n .. ")"
    if e.kind == "bool":
        return "(" .. n .. " != 0)"
    if e.kind == "str":
        return "std::string(" .. n .. " ? " .. n .. " : \"\")"
    return "*static_cast<" .. e.cls.qname .. " *>(" .. n .. ")"

func buf_ctype(e):
    if e.kind == "num":
        return "const " .. e.ct .. " *"
    if e.kind == "bool":
        return "const int32_t *"
    if e.kind == "obj":
        return "void **"
    return "const char *"

# the C parameters one argument becomes: [[ctype, name], ...]
const SIDES = ["k", "v", "c", "d"]

func cparams(ci, i):
    let n = "a" .. to_string(i)
    if ci.k == "vec":
        return [[buf_ctype(ci.e), n], ["int64_t", n .. "_n"]]
    if ci.k == "opt":
        return [["int32_t", n .. "_has"], scalar_cparam(ci.e, n)]
    if ci.k == "pair":
        return [scalar_cparam(ci.e, n .. "_a"), scalar_cparam(ci.e2, n .. "_b")]
    if ci.k == "var":
        let r = [["int32_t", n .. "_i"]]
        for q in range(len(ci.es)):
            r.append(scalar_cparam(ci.es[q], n .. "_" .. SIDES[q]))
        return r
    if ci.k == "tup":
        let r = []
        for q in range(len(ci.es)):
            r.append(scalar_cparam(ci.es[q], n .. "_" .. SIDES[q]))
        return r
    if ci.k == "sptr":
        return [["void *", n], ["void *", n .. "_s"]]
    if ci.k == "map":
        return [[buf_ctype(ci.kk), n .. "_k"], [buf_ctype(ci.e), n .. "_v"], ["int64_t", n .. "_n"]]
    return [[ci.ctype, n]]

func mkvec_expr(e, buf, n):
    if e.kind == "obj":
        return ("cxxgen_mkvec_op<" if e.byptr else "cxxgen_mkvec_o<") .. e.cls.qname .. ">(" .. buf .. ", " .. n .. ")"
    if e.kind == "str":
        return "cxxgen_mkvec_s(" .. buf .. ", " .. n .. ")"
    return "cxxgen_mkvec<" .. e.cpp .. ">(" .. buf .. ", " .. n .. ")"

func put_stmt(e, buf, x, own):
    if e.kind == "obj":
        if e.byptr:
            return "cxxgen_put_p(" .. buf .. ", static_cast<void *>(" .. x .. "));"
        if own:
            return "cxxgen_put_p(" .. buf .. ", static_cast<void *>(new " .. e.cls.qname .. "(" .. x .. ")));"
        return "cxxgen_put_p(" .. buf .. ", static_cast<void *>(const_cast<" .. e.cls.qname .. " *>(&" .. x .. ")));"
    if e.kind == "str":
        return "cxxgen_put_s(" .. buf .. ", " .. x .. ");"
    return "cxxgen_put<" .. ("int32_t" if e.kind == "bool" else e.ct) .. ">(" .. buf .. ", " .. x .. ");"

# how a C++ type crosses the C boundary: {k, ctype, cpp, cls, en} or nil (unsupported)
#  k: void | int | float | bool | enum | str | cstr | obj (class pointer / reference / value) | ptr (numeric or void pointer)
func classify(m, t, ns, is_ret):
    let b = t.base
    if b == "void" and t.ptr == 0:
        return {k: "void", ctype: "void"}
    if (b == "std::string" or b == "string") and t.ptr == 0:
        return {k: "str", ctype: "const char *", byval: t.ref == 0}
    if (b == "std::string_view" or b == "string_view") and t.ptr == 0:
        return {k: "str", ctype: "const char *", byval: true, view: true}
    let sq = classify_seq(m, t, is_ret, ns)
    if sq != nil:
        return sq
    if b == "char" and t.ptr == 1 and t.const:
        return {k: "cstr", ctype: "const char *"}
    if b == "std::string_view" or b == "string_view":
        return nil
    if has(PRIM, b) and t.ptr == 0 and t.ref == 0:
        let pm = PRIM[b]
        return {k: pm[1], ctype: pm[0], cpp: b}
    if has(PRIM, b) and t.ptr == 0 and t.ref == 1 and t.const:
        let pm = PRIM[b]
        return {k: pm[1], ctype: pm[0], cpp: b}
    if has(PRIM, b) and t.ptr >= 1 and t.ptr <= 2 and t.ref == 0 and b != "void":
        return {k: "ptr", ctype: PRIM[b][0] .. " *", cpp: b .. " *"}
    if b == "void" and t.ptr == 1:
        return {k: "ptr", ctype: "void *", cpp: "void *"}
    let en = find_enum(m, b, ns)
    if en != nil and t.ptr == 0:
        return {k: "enum", ctype: "int32_t", cpp: en.qname, en: en}
    let c = find_class(m, b, ns)
    if c != nil:
        if t.ptr == 1 and t.ref == 0:
            return {k: "obj", ctype: "void *", cls: c, how: "ptr"}
        if t.ptr == 0 and t.ref == 0:
            return {k: "obj", ctype: "void *", cls: c, how: "val"}
        if t.ptr == 0 and t.ref >= 1:
            return {k: "obj", ctype: "void *", cls: c, how: "ref"}
    return nil

# ---- C++ wrapper emission ----------------------------------------------------------------------------------
func cname(prefix, parts):
    return prefix .. "_" .. parts.join("_").replace("::", "_")

func arg_expr(ci, i):
    let a = "a" .. to_string(i)
    if ci.k == "fn":
        let ps = []
        let cs = []
        let cts = []
        for q in range(len(ci.fargs)):
            let fa = ci.fargs[q]
            ps.append(fa.text .. " x" .. to_string(q))
            cs.append(fn_arg_to_c(fa, "x" .. to_string(q)))
            cts.append(fa.ctype)
        let rc = ci.ret.ctype
        let fty = rc .. " (*)(" .. (cts.join(", ") if len(cts) > 0 else "void") .. ")"
        let call = "f(" .. cs.join(", ") .. ")"
        let rt = ci.ret.text
        let stmt = call .. ";"
        if ci.ret.k == "bool":
            stmt = "return " .. call .. " != 0;"
        elif ci.ret.k != "void":
            stmt = "return static_cast<" .. rt .. ">(" .. call .. ");"
        return "(" .. a .. " ? " .. ci.cpp .. "([f = reinterpret_cast<" .. fty .. ">(" .. a .. ")](" .. ps.join(", ") .. ") -> " .. rt .. " { " .. stmt .. " }) : " .. ci.cpp .. "())"
    if ci.k == "opt":
        return "(" .. a .. "_has ? " .. ci.cpp .. "(" .. scalar_cexpr(ci.e, a) .. ") : " .. ci.cpp .. "())"
    if ci.k == "pair":
        return ci.cpp .. "(" .. scalar_cexpr(ci.e, a .. "_a") .. ", " .. scalar_cexpr(ci.e2, a .. "_b") .. ")"
    if ci.k == "var":
        let r = ""
        for q in range(len(ci.es)):
            let one = ci.cpp .. "(" .. scalar_cexpr(ci.es[q], a .. "_" .. SIDES[q]) .. ")"
            if q == len(ci.es) - 1:
                r = r .. one
            else:
                r = r .. "(" .. a .. "_i == " .. to_string(q) .. " ? " .. one .. " : "
        for q in range(len(ci.es) - 1):
            r = r .. ")"
        return r
    if ci.k == "tup":
        let xs = []
        for q in range(len(ci.es)):
            xs.append(scalar_cexpr(ci.es[q], a .. "_" .. SIDES[q]))
        return ci.cpp .. "(" .. xs.join(", ") .. ")"
    if ci.k == "sptr":
        return "cxxgen_sp<" .. ci.cls.qname .. ">(" .. a .. ", " .. a .. "_s)"
    if ci.k == "uptr":
        return "std::unique_ptr<" .. ci.cls.qname .. ">(static_cast<" .. ci.cls.qname .. " *>(" .. a .. "))"
    if ci.k == "vec":
        if ci.set:
            return "cxxgen_toset<" .. ci.cpp .. ">(" .. mkvec_expr(ci.e, a, a .. "_n") .. ")"
        return mkvec_expr(ci.e, a, a .. "_n")
    if ci.k == "map":
        return "cxxgen_mkmap<" .. ci.cpp .. ">(" .. mkvec_expr(ci.kk, a .. "_k", a .. "_n") .. ", " .. mkvec_expr(ci.e, a .. "_v", a .. "_n") .. ")"
    if ci.k == "bool":
        return "(" .. a .. " != 0)"
    if ci.k == "enum":
        return "static_cast<" .. ci.cpp .. ">(" .. a .. ")"
    if ci.k == "str":
        if has(ci, "view") and ci.view:
            return "std::string_view(" .. a .. " ? " .. a .. " : \"\")"
        return "std::string(" .. a .. " ? " .. a .. " : \"\")"
    if ci.k == "obj":
        let q = ci.cls.qname
        if ci.how == "ptr":
            return "static_cast<" .. q .. " *>(" .. a .. ")"
        return "*static_cast<" .. q .. " *>(" .. a .. ")"
    if ci.k == "ptr":
        return "static_cast<" .. ci.cpp .. ">(" .. a .. ")"
    if ci.k == "int" or ci.k == "float":
        return "static_cast<" .. ci.cpp .. ">(" .. a .. ")"
    return a

# the wrapper for one function: returns the {cname, ret, args:[ci], ...} info or nil
func wrap_func(m, out, prefix, f, cls, owner_cls, ns, kind):
    # kind: "method" | "static" | "free" | "ctor"
    let args = []
    for pr in f.params:
        let ci = classify(m, pr.type, ns, false)
        if ci == nil or ci.k == "void":
            warn((cls.qname .. "::" if cls != nil else "") .. f.name .. ": unsupported parameter type `" .. pr.type.raw .. "`: skipped")
            return nil
        args.append(ci)
    let ret = nil
    if kind != "ctor":
        ret = classify(m, f.ret, ns, true)
        if ret == nil:
            warn((cls.qname .. "::" if cls != nil else "") .. f.name .. ": unsupported return type `" .. f.ret.raw .. "`: skipped")
            return nil
    let cs = []
    if kind == "method":
        cs.append("void *self")
    for i in range(len(args)):
        for cp in cparams(args[i], i):
            cs.append(cp[0] .. " " .. cp[1])
    let call_args = []
    for i in range(len(args)):
        call_args.append(arg_expr(args[i], i))
    let callee = ""
    if kind == "method":
        callee = "static_cast<" .. owner_cls.qname .. " *>(self)->" .. (f.cxx if f.cxx != nil else f.name)
    elif kind == "static":
        callee = cls.qname .. "::" .. f.name
    elif kind == "free":
        callee = (f.ns .. "::" if f.ns != "" else "") .. (f.cxx if f.cxx != nil else f.name)
    let call = callee .. "(" .. call_args.join(", ") .. ")"
    if f.field == "get":
        call = callee
    elif f.field == "set":
        call = callee .. " = " .. call_args[0]
    let rt = "void"
    let body = ""
    if kind == "ctor":
        rt = "void *"
        body = "return static_cast<void *>(new " .. cls.qname .. "(" .. call_args.join(", ") .. "));"
    else:
        rt = ret.ctype
        if ret.k == "void":
            body = call .. "; return;"
        elif ret.k == "bool":
            body = "return (" .. call .. ") ? 1 : 0;"
        elif ret.k == "int" or ret.k == "float" or ret.k == "enum":
            body = "return static_cast<" .. ret.ctype .. ">(" .. call .. ");"
        elif ret.k == "opt":
            body = "auto r = " .. call .. "; if (!r) return 0; g_retk.clear(); " .. put_stmt(ret.e, "g_retk", "(*r)", ret.own) .. " return 1;"
        elif ret.k == "pair":
            body = "auto r = " .. call .. "; g_retk.clear(); g_retv.clear(); " .. put_stmt(ret.e, "g_retk", "r.first", ret.own) .. " " .. put_stmt(ret.e2, "g_retv", "r.second", ret.own) .. " return 1;"
        elif ret.k == "var":
            let b = "auto r = " .. call .. "; g_retv.clear(); switch (r.index()) { "
            for q in range(len(ret.es)):
                b = b .. "case " .. to_string(q) .. ": " .. put_stmt(ret.es[q], "g_retv", "std::get<" .. to_string(q) .. ">(r)", true) .. " break; "
            body = b .. "default: break; } return static_cast<int32_t>(r.index());"
        elif ret.k == "tup":
            let b = "auto r = " .. call .. "; "
            for q in range(len(ret.es)):
                b = b .. "g_ret" .. SIDES[q] .. ".clear(); " .. put_stmt(ret.es[q], "g_ret" .. SIDES[q], "std::get<" .. to_string(q) .. ">(r)", ret.own) .. " "
            body = b .. "return 1;"
        elif ret.k == "sptr":
            body = "auto r = " .. call .. "; if (!r) return nullptr; return static_cast<void *>(new std::shared_ptr<" .. ret.cls.qname .. ">(r));"
        elif ret.k == "uptr":
            body = "return static_cast<void *>(" .. call .. ".release());"
        elif ret.k == "vec":
            body = "auto r = " .. call .. "; g_retk.clear(); for (const auto &x : r) " .. put_stmt(ret.e, "g_retk", "x", ret.own) .. " return static_cast<int64_t>(r.size());"
        elif ret.k == "map":
            body = "auto r = " .. call .. "; g_retk.clear(); g_retv.clear(); for (const auto &kv : r) { " .. put_stmt(ret.kk, "g_retk", "kv.first", ret.own) .. " " .. put_stmt(ret.e, "g_retv", "kv.second", ret.own) .. " } return static_cast<int64_t>(r.size());"
        elif ret.k == "str":
            body = "g_ret = std::string(" .. call .. "); return g_ret.c_str();"
        elif ret.k == "cstr":
            body = "return " .. call .. ";"
        elif ret.k == "ptr":
            body = "return static_cast<void *>(" .. call .. ");"
        elif ret.k == "obj":
            if ret.how == "ptr":
                body = "return static_cast<void *>(" .. call .. ");"
            elif ret.how == "ref":
                body = "return static_cast<void *>(&(" .. call .. "));"
            else:
                body = "return static_cast<void *>(new " .. ret.cls.qname .. "(" .. call .. "));"
    let nm = ""
    if kind == "free":
        nm = cname(prefix, [f.name])
    else:
        nm = cname(prefix, [cls.qname, f.name]) if kind != "ctor" else cname(prefix, [cls.qname])
    return {name: nm, rt: rt, cs: cs, body: body, args: args, ret: ret, f: f, kind: kind, cls: cls, params: f.params}

func emit_wrapper(out, w):
    let sig = w.rt .. " " .. w.name .. "(" .. (w.cs.join(", ") if len(w.cs) > 0 else "void") .. ")"
    out.append("extern \"C\" " .. sig .. " {")
    out.append("    try { " .. w.body .. " }")
    out.append("    catch (const std::exception &e) { g_err = e.what(); }")
    out.append("    catch (...) { g_err = \"unknown C++ exception\"; }")
    if w.rt != "void":
        out.append("    return static_cast<" .. w.rt .. ">(0);")
    out.append("}")

# ---- gathering what to bind --------------------------------------------------------------------------------
# a class's callable members including those of its (known, single) base
func class_methods(m, cls, seen):
    let out = []
    for b in cls.bases:
        let bc = find_class(m, b, cls.ns)
        if bc != nil and not seen.contains(bc.qname):
            seen.append(bc.qname)
            for x in class_methods(m, bc, seen):
                out.append(x)
    # a derived method hides a base method of the same name and arity
    let keep = []
    for o in out:
        let hidden = false
        for f in cls.methods:
            if o.name == f.name and len(o.params) == len(f.params) and o.static == f.static:
                hidden = true
        if not hidden:
            keep.append(o)
    out = keep
    for f in cls.methods:
        out.append(f)
    return out

let HASDER = {}   # qname -> true for classes that some other class derives from
let ANCS = {}     # qname -> the ancestor classes (transitive)

func ancestors(m, cls, out):
    for b in cls.bases:
        let bc = find_class(m, b, cls.ns)
        if bc != nil:
            let dup = false
            for o in out:
                if o.qname == bc.qname:
                    dup = true
            if not dup:
                out.append(bc)
                ancestors(m, bc, out)
    return out

# a function with default arguments becomes one function per argument count (the C++ default applies in the call that omits them)
func clone_fn(f, params):
    let g = {}
    for k in ["name", "ret", "const", "static", "virtual", "pure", "ctor", "dtor", "deleted", "ns", "cxx", "hook", "field"]:
        g[k] = f[k] if has(f, k) else nil
    let ps = []
    for q in params:
        ps.append({type: q.type, name: q.name, def: nil})
    g.params = ps
    return g

func expand_defaults(fl):
    let out = []
    for f in fl:
        let first = len(f.params)
        for k in range(len(f.params)):
            if f.params[k].def != nil:
                first = k
                break
        if first == len(f.params):
            out.append(f)
            continue
        let n = len(f.params)
        while n >= first:
            out.append(clone_fn(f, f.params.slice(0, n)))
            n -= 1
    return out

# getters / setters for the public data members of a class and its bases
func field_accessors(m, cls, seen):
    let out = []
    for b in cls.bases:
        let bc = find_class(m, b, cls.ns)
        if bc != nil and not seen.contains(bc.qname):
            seen.append(bc.qname)
            for x in field_accessors(m, bc, seen):
                out.append(x)
    for fd in cls.fields:
        let rt = fd.type
        let gt = {base: rt.base, ptr: rt.ptr, ref: rt.ref, const: rt.const, raw: rt.raw}
        let ci = nil
        if gt.ptr == 0 and gt.ref == 0 and find_class(m, gt.base, cls.ns) != nil:
            gt.ref = 1
        out.append({name: "get_" .. fd.name, ret: gt, params: [], const: true, static: false, virtual: false, pure: false, ctor: false, dtor: false, deleted: false, ns: "", cxx: fd.name, hook: nil, field: "get"})
        if not fd.const:
            let st = {base: rt.base, ptr: rt.ptr, ref: 0, const: true, raw: rt.raw}
            if st.ptr == 0 and find_class(m, st.base, cls.ns) != nil:
                st.ref = 1
            out.append({name: "set_" .. fd.name, ret: {base: "void", ptr: 0, ref: 0, const: false, raw: "void"}, params: [{type: st, name: "v", def: nil}], const: false, static: false, virtual: false, pure: false, ctor: false, dtor: false, deleted: false, ns: "", cxx: fd.name, hook: nil, field: "set"})
    return out

func pyname(s):
    return s.replace("::", "_")

# ---- Sprint emission ---------------------------------------------------------------------------------------
func conv_arg(ci, expr):
    if ci.k == "bool":
        return "(1 if " .. expr .. " else 0)"
    if ci.k == "obj":
        if ci.cls != nil and has(HASDER, ci.cls.qname):
            return "_hb(" .. expr .. ", \"" .. ci.cls.sname .. "\")"
        return "_h(" .. expr .. ")"
    return expr

# emits the statements that build the C arguments of the arguments exprs[i] and returns the C argument expressions
func seq_src(L, e, x, tmp, pad):
    # the list whose values go into the buffer: class elements become handles
    if e.kind != "obj":
        return x
    L.append(pad .. "let " .. tmp .. " = []")
    L.append(pad .. "for _o in " .. x .. ":")
    L.append(pad .. "    " .. tmp .. ".append(_h(_o))")
    return tmp

func seq_buf_ct(e):
    if e.kind == "obj":
        return "int64_t"
    return "int32_t" if e.kind == "bool" else e.ct

let POST = []   # statements to run right after the call (releasing scoped callbacks)

func fn_conv_in(ci, c):
    if ci.k == "bool":
        return "(" .. c .. " != 0)"
    if ci.k == "obj":
        return "_wrap_" .. ci.cls.sname .. "(" .. c .. ", false)"
    return c

func flush_post(L, pad):
    for ln in POST:
        L.append(pad .. ln)
    POST.clear()

func prep_args(L, args, exprs, pad):
    let out = []
    POST.clear()
    for i in range(len(args)):
        let ci = args[i]
        let x = exprs[i]
        let ix = to_string(i)
        if ci.k == "fn":
            let names = []
            let cts = []
            for q in range(len(ci.fargs)):
                names.append("c" .. to_string(q))
                cts.append(ci.fargs[q].ctype)
            let conv = []
            for q in range(len(ci.fargs)):
                conv.append(fn_conv_in(ci.fargs[q], "c" .. to_string(q)))
            let body = "_fn" .. ix .. "(" .. conv.join(", ") .. ")"
            if ci.ret.k == "bool":
                body = "(1 if " .. body .. " else 0)"
            L.append(pad .. "let _fn" .. ix .. " = " .. x)
            L.append(pad .. "let _cb" .. ix .. " = nil")
            L.append(pad .. "if _fn" .. ix .. " != nil:")
            L.append(pad .. "    _cb" .. ix .. " = ffi.callback(\"" .. ci.ret.ctype .. "(" .. cts.join(", ") .. ")\", (" .. names.join(", ") .. ") => " .. body .. ")")
            out.append("_cb" .. ix)
            if ci.scoped:
                POST.append("if _cb" .. ix .. " != nil:")
                POST.append("    _cb" .. ix .. ".release()")
            continue
        if ci.k == "vec":
            if ci.e.kind == "str":
                L.append(pad .. "let _b" .. ix .. " = _buf_str(" .. x .. ")")
                out.append("_b" .. ix)
            else:
                let src = seq_src(L, ci.e, x, "_s" .. ix, pad)
                L.append(pad .. "let _b" .. ix .. " = _buf_num(\"" .. seq_buf_ct(ci.e) .. "\", " .. src .. ", " .. ("true" if ci.e.kind == "bool" else "false") .. ")")
                out.append("ffi.addr(_b" .. ix .. ")")
            out.append("len(" .. x .. ")")
        elif ci.k == "map":
            L.append(pad .. "let _k" .. ix .. " = []")
            L.append(pad .. "let _v" .. ix .. " = []")
            L.append(pad .. "for _x in " .. x .. ":")
            L.append(pad .. "    _k" .. ix .. ".append(_x)")
            L.append(pad .. "    _v" .. ix .. ".append(" .. x .. "[_x])")
            for pr in [["_b", ci.kk, "_k"], ["_c", ci.e, "_v"]]:
                let e = pr[1]
                if e.kind == "str":
                    L.append(pad .. "let " .. pr[0] .. ix .. " = _buf_str(" .. pr[2] .. ix .. ")")
                    out.append(pr[0] .. ix)
                else:
                    let src = seq_src(L, e, pr[2] .. ix, "_s" .. pr[0] .. ix, pad)
                    L.append(pad .. "let " .. pr[0] .. ix .. " = _buf_num(\"" .. seq_buf_ct(e) .. "\", " .. src .. ", " .. ("true" if e.kind == "bool" else "false") .. ")")
                    out.append("ffi.addr(" .. pr[0] .. ix .. ")")
            out.append("len(" .. x .. ")")
        elif ci.k == "opt":
            out.append("(0 if " .. x .. " == nil else 1)")
            out.append(scalar_py(ci.e, x, true))
        elif ci.k == "pair":
            out.append(scalar_py(ci.e, x .. "[0]", false))
            out.append(scalar_py(ci.e2, x .. "[1]", false))
        elif ci.k == "var":
            let ks = []
            for e in ci.es:
                ks.append("\"" .. ("f" if (e.kind == "num" and (e.ct == "double" or e.ct == "float")) else ("i" if e.kind == "num" else ("b" if e.kind == "bool" else "s"))) .. "\"")
            L.append(pad .. "let _vi" .. ix .. " = _vidx(" .. x .. ", [" .. ks.join(", ") .. "])")
            out.append("_vi" .. ix)
            for q in range(len(ci.es)):
                let zero = "\"\"" if ci.es[q].kind == "str" else ("false" if ci.es[q].kind == "bool" else "0")
                out.append(scalar_py(ci.es[q], "(" .. x .. " if _vi" .. ix .. " == " .. to_string(q) .. " else " .. zero .. ")", false))
        elif ci.k == "tup":
            for q in range(len(ci.es)):
                out.append(scalar_py(ci.es[q], x .. "[" .. to_string(q) .. "]", false))
        elif ci.k == "sptr":
            out.append("_h(" .. x .. ")")
            out.append("_share_" .. ci.cls.sname .. "(" .. x .. ")")
        elif ci.k == "uptr":
            out.append("_give(" .. x .. ")")
        else:
            out.append(conv_arg(ci, x))
    return out

# a scalar element as a C argument; optional: nil becomes the zero value
func scalar_py(e, x, opt):
    let zero = "0"
    if e.kind == "str":
        zero = "\"\""
    let v = x
    if e.kind == "bool":
        v = "(1 if " .. x .. " else 0)"
    elif e.kind == "obj":
        v = "_h(" .. x .. ")"
    if opt and e.kind != "obj":
        return "(" .. zero .. " if " .. x .. " == nil else " .. v .. ")"
    return v

# the one element stored in g_retk ("k") or g_retv ("v") by an optional / pair result
func ret_one(side, e, own):
    let kind = "int64_t" if e.kind == "obj" else (e.ct if e.kind == "num" else e.kind)
    let rd = "_ret_one(\"" .. side .. "\", \"" .. kind .. "\")"
    if e.kind == "obj":
        return "_wrap_" .. e.cls.sname .. "(" .. rd .. ", " .. ("true" if own else "false") .. ")"
    return rd

func seq_kind(e):
    if e.kind == "obj":
        return "int64_t"
    return e.ct if e.kind == "num" else e.kind

func conv_ret(ci, expr):
    if ci.k == "void":
        return nil
    if ci.k == "opt":
        return "(nil if " .. expr .. " == 0 else " .. ret_one("k", ci.e, ci.own) .. ")"
    if ci.k == "pair":
        return "[" .. ret_one("k", ci.e, ci.own) .. ", " .. ret_one("v", ci.e2, ci.own) .. "]"
    if ci.k == "var":
        let r = ""
        for q in range(len(ci.es)):
            let one = ret_one("v", ci.es[q], true)
            if q == len(ci.es) - 1:
                r = r .. one
            else:
                r = r .. "(" .. one .. " if " .. expr .. " == " .. to_string(q) .. " else "
        for q in range(len(ci.es) - 1):
            r = r .. ")"
        return r
    if ci.k == "tup":
        let xs = []
        for q in range(len(ci.es)):
            xs.append(ret_one(SIDES[q], ci.es[q], ci.own))
        return "[" .. xs.join(", ") .. "]"
    if ci.k == "sptr":
        return "_wrap_sp_" .. ci.cls.sname .. "(" .. expr .. ")"
    if ci.k == "uptr":
        return "_wrap_" .. ci.cls.sname .. "(" .. expr .. ", true)"
    if ci.k == "vec":
        let rv = "_ret_vec(\"" .. seq_kind(ci.e) .. "\", " .. expr .. ")"
        if ci.e.kind == "obj":
            return "_wrapl(" .. rv .. ", \"" .. ci.e.cls.sname .. "\", " .. ("true" if ci.own and not ci.e.byptr else "false") .. ")"
        return rv
    if ci.k == "map":
        let rm = "_ret_map(\"" .. seq_kind(ci.kk) .. "\", \"" .. seq_kind(ci.e) .. "\", " .. expr .. ")"
        if ci.e.kind == "obj":
            return "_wrapt(" .. rm .. ", \"" .. ci.e.cls.sname .. "\", " .. ("true" if ci.own and not ci.e.byptr else "false") .. ")"
        return rm
    if ci.k == "bool":
        return "(" .. expr .. ") != 0"
    if ci.k == "obj":
        let own = "true" if ci.how == "val" else "false"
        return "_wrap_" .. ci.cls.sname .. "(" .. expr .. ", " .. own .. ")"
    return expr

func kind_of(ci):
    if ci.k == "fn":
        return "fn"
    if ci.k == "pair" or ci.k == "tup":
        return "arr"
    if ci.k == "opt" or ci.k == "var":
        return "any"
    if ci.k == "sptr" or ci.k == "uptr":
        return "obj:" .. ci.cls.sname
    if ci.k == "vec":
        return "arr"
    if ci.k == "map":
        return "tab"
    if ci.k == "int" or ci.k == "enum":
        return "int"
    if ci.k == "float":
        return "float"
    if ci.k == "bool":
        return "bool"
    if ci.k == "str" or ci.k == "cstr":
        return "str"
    if ci.k == "obj":
        return "obj:" .. ci.cls.sname
    return "any"

func default_lit(d, ci):
    if d == nil:
        return nil
    if ci.k == "bool":
        return "true" if d == "true" else ("false" if d == "false" else nil)
    if ci.k == "int" or ci.k == "float" or ci.k == "enum":
        let t = d
        if t.ends_with("f") and ci.k == "float":
            t = t.slice(0, len(t) - 1)
        if len(t) > 0 and (is_digit(t[0]) or (t[0] == 45 and len(t) > 1)) and not t.contains(" "):
            return t
        return nil
    if ci.k == "str" or ci.k == "cstr":
        if len(d) >= 2 and d[0] == 34:
            return d
        if d == "\"\"" or d == "std :: string ( )" or d == "std :: string ( ) ":
            return "\"\""
        return nil
    return nil

func main():
    let a = sys.args
    let modname = "cxx"
    let libpath = "libcxx.so"
    let outdir = "."
    let hdrs = []
    let i = 0
    while i < len(a):
        if a[i] == "--module" and i + 1 < len(a):
            modname = a[i + 1]
            i += 2
        elif a[i] == "--lib" and i + 1 < len(a):
            libpath = a[i + 1]
            i += 2
        elif a[i] == "--out" and i + 1 < len(a):
            outdir = a[i + 1]
            i += 2
        elif a[i] == "--inst" and i + 1 < len(a):
            INSTS.append(a[i + 1])
            i += 2
        elif a[i] == "--strip" and i + 1 < len(a):
            STRIP.append(a[i + 1])
            i += 2
        else:
            hdrs.append(a[i])
            i += 1
    if len(hdrs) == 0:
        print("usage: cxxgen.sp --module NAME --lib LIBRARY.so --out DIR HEADER...")
        sys.exit(2)
    let m = Model()
    for h in hdrs:
        let p = P(clean_tokens(tokenize(fs.read_file(h))), m)
        parse_top(p)
    for spec in INSTS:
        instantiate(m, spec)
    generate(m, modname, libpath, outdir, hdrs)

func assign_names(m):
    for c in m.classes:
        let dup = 0
        for d in m.classes:
            if d.name == c.name:
                dup += 1
        c.sname = c.name if dup == 1 else pyname(c.qname)
    for e in m.enums:
        let dup = 0
        for d in m.enums:
            if d.name == e.name:
                dup += 1
        e.sname = e.name if dup == 1 else pyname(e.qname)

func generate(m, modname, libpath, outdir, hdrs):
    assign_names(m)
    let cpp = []
    cpp.append("// generated by cxxgen.sp: extern \"C\" wrappers for the C++ API; do not edit")
    cpp.append("#include <cstdint>")
    cpp.append("#include <exception>")
    cpp.append("#include <string>")
    for h in hdrs:
        let base = h
        let pos = rfind_str(h, "/")
        if pos >= 0:
            base = h.slice(pos + 1, len(h))
        cpp.append("#include \"" .. base .. "\"")
    for u in m.usings:
        cpp.append(u)
    cpp.append("#include <cstring>")
    cpp.append("#include <memory>")
    cpp.append("#include <string_view>")
    cpp.append("#include <optional>")
    cpp.append("#include <utility>")
    cpp.append("template <class T> static std::shared_ptr<T> cxxgen_sp(void *p, void *s) { if (s) return *static_cast<std::shared_ptr<T> *>(s); if (!p) return nullptr; return std::shared_ptr<T>(static_cast<T *>(p), [](T *) {}); }")
    cpp.append("#include <map>")
    cpp.append("#include <unordered_map>")
    cpp.append("#include <vector>")
    cpp.append("#include <set>")
    cpp.append("#include <unordered_set>")
    cpp.append("template <class S, class V> static S cxxgen_toset(const V &v) { return S(v.begin(), v.end()); }")
    cpp.append("static thread_local std::string g_err;")
    cpp.append("static thread_local std::string g_retk;   // std::vector / std::map results: elements as packed C values (strings NUL-terminated)")
    cpp.append("static thread_local std::string g_retv;")
    cpp.append("static thread_local std::string g_retc;")
    cpp.append("static thread_local std::string g_retd;")
    cpp.append("#include <tuple>")
    cpp.append("#include <variant>")
    for sd in ["c", "d"]:
        cpp.append("extern \"C\" const void *" .. modname .. "_ret" .. sd .. "(void) { return g_ret" .. sd .. ".data(); }")
        cpp.append("extern \"C\" int64_t " .. modname .. "_ret" .. sd .. "_len(void) { return static_cast<int64_t>(g_ret" .. sd .. ".size()); }")
    cpp.append("template <class T, class P> static std::vector<T> cxxgen_mkvec(const P *p, int64_t n) { std::vector<T> v; v.reserve(static_cast<size_t>(n)); for (int64_t i = 0; i < n; i++) v.push_back(static_cast<T>(p[i])); return v; }")
    cpp.append("template <class T> static std::vector<T> cxxgen_mkvec_o(void *const *p, int64_t n) { std::vector<T> v; for (int64_t i = 0; i < n; i++) v.push_back(*static_cast<T *>(p[i])); return v; }")
    cpp.append("template <class T> static std::vector<T *> cxxgen_mkvec_op(void *const *p, int64_t n) { std::vector<T *> v; for (int64_t i = 0; i < n; i++) v.push_back(static_cast<T *>(p[i])); return v; }")
    cpp.append("[[maybe_unused]] static void cxxgen_put_p(std::string &b, void *p) { b.append(reinterpret_cast<const char *>(&p), sizeof p); }")
    cpp.append("[[maybe_unused]] static std::vector<std::string> cxxgen_mkvec_s(const char *p, int64_t n) { std::vector<std::string> v; for (int64_t i = 0; i < n; i++) { v.emplace_back(p); p += std::strlen(p) + 1; } return v; }")
    cpp.append("template <class M, class K, class V> static M cxxgen_mkmap(const K &k, const V &v) { M m; for (size_t i = 0; i < k.size(); i++) m.emplace(k[i], v[i]); return m; }")
    cpp.append("template <class C, class X> static void cxxgen_put(std::string &b, const X &x) { C c = static_cast<C>(x); b.append(reinterpret_cast<const char *>(&c), sizeof c); }")
    cpp.append("[[maybe_unused]] static void cxxgen_put_s(std::string &b, const std::string &x) { b.append(x); b.push_back('\\0'); }")
    cpp.append("extern \"C\" const void *" .. modname .. "_retk(void) { return g_retk.data(); }")
    cpp.append("extern \"C\" int64_t " .. modname .. "_retk_len(void) { return static_cast<int64_t>(g_retk.size()); }")
    cpp.append("extern \"C\" const void *" .. modname .. "_retv(void) { return g_retv.data(); }")
    cpp.append("extern \"C\" int64_t " .. modname .. "_retv_len(void) { return static_cast<int64_t>(g_retv.size()); }")
    cpp.append("static thread_local std::string g_ret;")
    cpp.append("extern \"C\" const char *" .. modname .. "_error(void) { return g_err.empty() ? nullptr : g_err.c_str(); }")
    cpp.append("extern \"C\" void " .. modname .. "_clear(void) { g_err.clear(); }")
    let ws = []   # wrapper infos in emission order
    let cdefs = []
    let cls_info = []
    for cls in m.classes:
        ANCS[cls.qname] = ancestors(m, cls, [])
        for a in ANCS[cls.qname]:
            HASDER[a.qname] = true
    for cls in m.classes:
        let info = {cls: cls, ctors: [], methods: [], statics: []}
        if not cls.abstract:
            let nth = 0
            for f in expand_defaults(cls.ctors):
                let w = wrap_func(m, cpp, modname, f, cls, cls, cls.ns, "ctor")
                if w != nil:
                    w.name = w.name .. "_new" .. ("" if nth == 0 else to_string(nth))
                    nth += 1
                    info.ctors.append(w)
            if len(cls.ctors) == 0:
                let f0 = {name: cls.name, ret: nil, params: [], const: false, static: false, virtual: false, pure: false, ctor: true, dtor: false}
                let w = wrap_func(m, cpp, modname, f0, cls, cls, cls.ns, "ctor")
                w.name = w.name .. "_new"
                info.ctors.append(w)
        let all = expand_defaults(class_methods(m, cls, []))
        for fa in field_accessors(m, cls, []):
            all.append(fa)
        let nth = {}
        for f in all:
            let w = wrap_func(m, cpp, modname, f, cls, cls, cls.ns, "static" if f.static else "method")
            if w == nil:
                continue
            # overloads: the wrapper names get an index
            let key = f.name
            if has(nth, key):
                nth[key] += 1
                w.name = w.name .. "_" .. to_string(nth[key])
            else:
                nth[key] = 0
            if f.static:
                info.statics.append(w)
            else:
                info.methods.append(w)
        cls_info.append(info)
    let free = []
    let nthf = {}
    for f in expand_defaults(m.funcs):
        let w = wrap_func(m, cpp, modname, f, nil, nil, f.ns, "free")
        if w == nil:
            continue
        if has(nthf, f.name):
            nthf[f.name] += 1
            w.name = w.name .. "_" .. to_string(nthf[f.name])
        else:
            nthf[f.name] = 0
        free.append(w)
    # emit C++
    for info in cls_info:
        for w in info.ctors:
            emit_wrapper(cpp, w)
        for w in info.methods:
            emit_wrapper(cpp, w)
        for w in info.statics:
            emit_wrapper(cpp, w)
        cpp.append("extern \"C\" void " .. cname(modname, [info.cls.qname]) .. "_delete(void *p) { delete static_cast<" .. info.cls.qname .. " *>(p); }")
        let cq = info.cls.qname
        let cc = cname(modname, [cq])
        for an in ANCS[cq]:
            cpp.append("extern \"C\" void *" .. cc .. "_as_" .. an.sname .. "(void *p) { return static_cast<void *>(static_cast<" .. an.qname .. " *>(static_cast<" .. cq .. " *>(p))); }")
        cpp.append("extern \"C\" void *" .. cc .. "_share(void *p) { return new std::shared_ptr<" .. cq .. ">(static_cast<" .. cq .. " *>(p)); }")
        cpp.append("extern \"C\" void *" .. cc .. "_share_borrowed(void *p) { return new std::shared_ptr<" .. cq .. ">(static_cast<" .. cq .. " *>(p), [](" .. cq .. " *) {}); }")
        cpp.append("extern \"C\" void " .. cc .. "_unshare(void *s) { delete static_cast<std::shared_ptr<" .. cq .. "> *>(s); }")
        cpp.append("extern \"C\" void *" .. cc .. "_sp_get(void *s) { return static_cast<void *>(static_cast<std::shared_ptr<" .. cq .. "> *>(s)->get()); }")
    for w in free:
        emit_wrapper(cpp, w)
    fs.write_file(outdir .. "/" .. modname .. "_wrap.cpp", cpp.join("\n") .. "\n")
    emit_sprint(m, modname, libpath, outdir, cls_info, free)

func cdecl_of(w):
    let ps = []
    if w.kind == "method":
        ps.append("void *self")
    for k in range(len(w.args)):
        for cp in cparams(w.args[k], k):
            ps.append(cp[0] .. " " .. cp[1])
    return w.rt .. " " .. w.name .. "(" .. (ps.join(", ") if len(ps) > 0 else "void") .. ");"

func pyparams(w, with_self):
    let ps = []
    if with_self:
        ps.append("self")
    let seen_default = false
    for k in range(len(w.args)):
        let nm = "a" .. to_string(k)
        let d = default_lit(w.params[k].def, w.args[k])
        if d != nil:
            seen_default = true
            ps.append(nm .. " = " .. d)
        elif seen_default:
            ps.append(nm .. " = nil")
        else:
            ps.append(nm)
    return ps

func call_expr(L, w, self_expr, pad):
    let cs = []
    if w.kind == "method":
        cs.append(self_expr .. ".h")
    let ex = []
    for k in range(len(w.args)):
        ex.append("a" .. to_string(k))
    for c in prep_args(L, w.args, ex, pad):
        cs.append(c)
    return "_f." .. w.name .. "(" .. cs.join(", ") .. ")"

# the body of a wrapper call: check the C++ error flag, convert the result
func emit_call_body(L, w, indent, self_expr):
    let pad = ""
    for k in range(indent):
        pad = pad .. " "
    let c = call_expr(L, w, self_expr, pad)
    if w.rt == "void" and w.kind != "ctor":
        L.append(pad .. c)
        flush_post(L, pad)
        L.append(pad .. "_check()")
        return
    L.append(pad .. "let r = " .. c)
    flush_post(L, pad)
    L.append(pad .. "_check()")
    if w.kind == "ctor":
        L.append(pad .. "return r")
        return
    let cv = conv_ret(w.ret, "r")
    L.append(pad .. "return " .. cv)

func emit_sprint(m, modname, libpath, outdir, cls_info, free):
    let L = []
    L.append("# generated by cxxgen.sp from the C++ API; do not edit")
    L.append("import ffi")
    L.append("")
    let names = [modname .. "_error", modname .. "_clear", modname .. "_retk", modname .. "_retk_len", modname .. "_retv", modname .. "_retv_len", modname .. "_retc", modname .. "_retc_len", modname .. "_retd", modname .. "_retd_len"]
    for sd in ["c", "d"]:
        L.append("ffi.cdef(\"const void *" .. modname .. "_ret" .. sd .. "(void);\")")
        L.append("ffi.cdef(\"int64_t " .. modname .. "_ret" .. sd .. "_len(void);\")")
    L.append("ffi.cdef(\"const void *" .. modname .. "_retk(void);\")")
    L.append("ffi.cdef(\"int64_t " .. modname .. "_retk_len(void);\")")
    L.append("ffi.cdef(\"const void *" .. modname .. "_retv(void);\")")
    L.append("ffi.cdef(\"int64_t " .. modname .. "_retv_len(void);\")")
    L.append("ffi.cdef(\"const char *" .. modname .. "_error(void);\")")
    L.append("ffi.cdef(\"void " .. modname .. "_clear(void);\")")
    for info in cls_info:
        let dn = cname(modname, [info.cls.qname]) .. "_delete"
        L.append("ffi.cdef(\"void " .. dn .. "(void *p);\")")
        names.append(dn)
        let cc0 = cname(modname, [info.cls.qname])
        L.append("ffi.cdef(\"void * " .. cc0 .. "_share(void *p);\")")
        L.append("ffi.cdef(\"void * " .. cc0 .. "_share_borrowed(void *p);\")")
        L.append("ffi.cdef(\"void " .. cc0 .. "_unshare(void *s);\")")
        L.append("ffi.cdef(\"void * " .. cc0 .. "_sp_get(void *s);\")")
        for an in ANCS[info.cls.qname]:
            L.append("ffi.cdef(\"void * " .. cc0 .. "_as_" .. an.sname .. "(void *p);\")")
            names.append(cc0 .. "_as_" .. an.sname)
        names.append(cc0 .. "_share")
        names.append(cc0 .. "_share_borrowed")
        names.append(cc0 .. "_unshare")
        names.append(cc0 .. "_sp_get")
        for w in info.ctors:
            L.append("ffi.cdef(\"" .. cdecl_of(w) .. "\")")
            names.append(w.name)
        for w in info.methods:
            L.append("ffi.cdef(\"" .. cdecl_of(w) .. "\")")
            names.append(w.name)
        for w in info.statics:
            L.append("ffi.cdef(\"" .. cdecl_of(w) .. "\")")
            names.append(w.name)
    for w in free:
        L.append("ffi.cdef(\"" .. cdecl_of(w) .. "\")")
        names.append(w.name)
    L.append("")
    L.append("let _lib = ffi.open(\"" .. libpath .. "\")")
    L.append("let _f = _lib.bind([" .. names.map(n => "\"" .. n .. "\"").join(", ") .. "])")
    L.append("let _ADOPT = {}")
    L.append("let _cls = {}")
    L.append("")
    L.append("func _check():")
    L.append("    let e = _f." .. modname .. "_error()")
    L.append("    if e != nil:")
    L.append("        _f." .. modname .. "_clear()")
    L.append("        throw error(\"CxxError\", e)")
    L.append("")
    L.append("# an owned C++ object is deleted when its Sprint object has been collected (the finalizer runs at a later ffi.collect()) or at close()")
    L.append("func _fin(tok, q):")
    L.append("    if tok.live:")
    L.append("        tok.live = false")
    L.append("        tok.del(tok.p)")
    L.append("")
    L.append("func _own(self, del, p):")
    L.append("    let tok = {live: true, del: del, p: p}")
    L.append("    self.tok = tok")
    L.append("    self.guard = ffi.gc(ffi.cast(\"char *\", p), (q) => _fin(tok, q))")
    L.append("")
    L.append("func _ret_one(side, kind):")
    L.append("    if side == \"k\":")
    L.append("        return _read_seq(_f." .. modname .. "_retk(), _f." .. modname .. "_retk_len(), kind, 1)[0]")
    L.append("    if side == \"c\":")
    L.append("        return _read_seq(_f." .. modname .. "_retc(), _f." .. modname .. "_retc_len(), kind, 1)[0]")
    L.append("    if side == \"d\":")
    L.append("        return _read_seq(_f." .. modname .. "_retd(), _f." .. modname .. "_retd_len(), kind, 1)[0]")
    L.append("    return _read_seq(_f." .. modname .. "_retv(), _f." .. modname .. "_retv_len(), kind, 1)[0]")
    L.append("")
    L.append("func _vidx(x, kinds):")
    L.append("    let t = type(x)")
    L.append("    let want = \"i\" if t == \"int\" else (\"f\" if t == \"float\" else (\"b\" if t == \"bool\" else \"s\"))")
    L.append("    for i in range(len(kinds)):")
    L.append("        if kinds[i] == want:")
    L.append("            return i")
    L.append("    if want == \"i\":")
    L.append("        for i in range(len(kinds)):")
    L.append("            if kinds[i] == \"f\":")
    L.append("                return i")
    L.append("    throw error(\"TypeError\", \"no variant alternative accepts \" .. t)")
    L.append("")
    L.append("func _give(x):")
    L.append("    if x == nil:")
    L.append("        return 0")
    L.append("    return x._give()")
    L.append("")
    L.append("func _buf_num(ct, xs, isbool):")
    L.append("    let n = len(xs)")
    L.append("    let b = ffi.new(ct .. \"[?]\", n if n > 0 else 1)")
    L.append("    for i in range(n):")
    L.append("        let x = xs[i]")
    L.append("        b[i] = (1 if x else 0) if isbool else x")
    L.append("    return b")
    L.append("")
    L.append("func _buf_str(xs):")
    L.append("    if len(xs) == 0:")
    L.append("        return \"\"")
    L.append("    return xs.join(\"\\0\") .. \"\\0\"")
    L.append("")
    L.append("func _read_seq(p, ln, kind, n):")
    L.append("    let out = []")
    L.append("    if n == 0:")
    L.append("        return out")
    L.append("    if kind == \"str\":")
    L.append("        let parts = ffi.string(p, ln).split(\"\\0\")")
    L.append("        for i in range(n):")
    L.append("            out.append(parts[i])")
    L.append("        return out")
    L.append("    let a = ffi.cast((\"int32_t\" if kind == \"bool\" else kind) .. \" *\", p)")
    L.append("    for i in range(n):")
    L.append("        out.append(a[i] != 0 if kind == \"bool\" else a[i])")
    L.append("    return out")
    L.append("")
    L.append("func _ret_vec(kind, n):")
    L.append("    return _read_seq(_f." .. modname .. "_retk(), _f." .. modname .. "_retk_len(), kind, n)")
    L.append("")
    L.append("func _ret_map(kk, kv, n):")
    L.append("    let ks = _read_seq(_f." .. modname .. "_retk(), _f." .. modname .. "_retk_len(), kk, n)")
    L.append("    let vs = _read_seq(_f." .. modname .. "_retv(), _f." .. modname .. "_retv_len(), kv, n)")
    L.append("    let t = {}")
    L.append("    for i in range(n):")
    L.append("        t[ks[i]] = vs[i]")
    L.append("    return t")
    L.append("")
    L.append("func _wrapl(hs, cn, own):")
    L.append("    let out = []")
    L.append("    for h in hs:")
    L.append("        out.append(_cls[cn](_ADOPT, h, own) if h != 0 else nil)")
    L.append("    return out")
    L.append("")
    L.append("func _wrapt(t, cn, own):")
    L.append("    for k in t:")
    L.append("        let h = t[k]")
    L.append("        t[k] = _cls[cn](_ADOPT, h, own) if h != 0 else nil")
    L.append("    return t")
    L.append("")
    L.append("func _hb(x, t):")
    L.append("    if x == nil:")
    L.append("        return 0")
    L.append("    if x.kind_name == t:")
    L.append("        return x.h")
    L.append("    return x._up(t)")
    L.append("")
    L.append("func _h(x):")
    L.append("    if x == nil:")
    L.append("        return 0")
    L.append("    return x.h")
    L.append("")
    L.append("# how well a value fits a parameter kind: 2 exact, 1 convertible, 0 no")
    L.append("func _fit(x, k):")
    L.append("    let t = type(x)")
    L.append("    if k == \"any\":")
    L.append("        return 1")
    L.append("    if k == \"int\":")
    L.append("        return 2 if t == \"int\" else (1 if t == \"bool\" else 0)")
    L.append("    if k == \"float\":")
    L.append("        return 2 if t == \"float\" else (1 if t == \"int\" else 0)")
    L.append("    if k == \"bool\":")
    L.append("        return 2 if t == \"bool\" else (1 if t == \"int\" else 0)")
    L.append("    if k == \"str\":")
    L.append("        return 2 if t == \"string\" else 0")
    L.append("    if k == \"fn\":")
    L.append("        return 2 if t == \"function\" or x == nil else 0")
    L.append("    if k == \"arr\":")
    L.append("        return 2 if t == \"array\" else 0")
    L.append("    if k == \"tab\":")
    L.append("        return 2 if t == \"table\" else 0")
    L.append("    if t == \"instance\" or x == nil:")
    L.append("        return 2 if x == nil or x.kind_name == k.slice(4, len(k)) else 1")
    L.append("    return 0")
    L.append("")
    L.append("func _pick(args, sigs):")
    L.append("    let best = -1")
    L.append("    let score = -1")
    L.append("    for i in range(len(sigs)):")
    L.append("        let sg = sigs[i]")
    L.append("        if len(sg) != len(args):")
    L.append("            continue")
    L.append("        let s = 0")
    L.append("        let ok = true")
    L.append("        for j in range(len(sg)):")
    L.append("            let q = _fit(args[j], sg[j])")
    L.append("            if q == 0:")
    L.append("                ok = false")
    L.append("                break")
    L.append("            s += q")
    L.append("        if ok and s > score:")
    L.append("            best = i")
    L.append("            score = s")
    L.append("    if best < 0:")
    L.append("        throw error(\"TypeError\", \"no overload matches these arguments\")")
    L.append("    return best")
    L.append("")
    for c in m.consts:
        L.append("export let " .. c.name .. " = " .. c.value)
    # enums
    for en in m.enums:
        let tn = en.sname
        let items = en.values.map(v => v[0] .. ": " .. to_string(v[1]))
        L.append("export let " .. tn .. " = {" .. items.join(", ") .. "}")
        if not en.scoped:
            for v in en.values:
                L.append("export let " .. v[0] .. " = " .. to_string(v[1]))
    L.append("")
    # class wrappers (forward-declared factories first)
    for info in cls_info:
        let cn = info.cls.sname
        L.append("func _share_" .. cn .. "(x):")
        L.append("    if x == nil:")
        L.append("        return 0")
        L.append("    return x._share()")
        L.append("")
        L.append("func _wrap_sp_" .. cn .. "(s):")
        L.append("    if s == 0 or s == nil:")
        L.append("        return nil")
        L.append("    let o = _cls[\"" .. cn .. "\"](_ADOPT, _f." .. cname(modname, [info.cls.qname]) .. "_sp_get(s), false)")
        L.append("    o.shp = s")
        L.append("    _own(o, _f." .. cname(modname, [info.cls.qname]) .. "_unshare, s)")
        L.append("    return o")
        L.append("")
        L.append("func _wrap_" .. cn .. "(h, own):")
        L.append("    if h == 0 or h == nil:")
        L.append("        return nil")
        L.append("    return _cls[\"" .. cn .. "\"](_ADOPT, h, own)")
        L.append("")
    for info in cls_info:
        emit_class(L, modname, info)
    for w in free:
        emit_free(L, w)
    fs.write_file(outdir .. "/" .. modname .. ".sp", L.join("\n") .. "\n")

func emit_free(L, w):
    let fn = w.f.name
    L.append("export func " .. fn .. "(" .. pyparams(w, false).join(", ") .. "):")
    emit_call_body(L, w, 4, nil)
    L.append("")

func emit_class(L, modname, info):
    let cn = info.cls.sname
    L.append("export class " .. cn .. ":")
    L.append("    let h = 0")
    L.append("    let own = false")
    L.append("    let tok = nil")
    L.append("    let guard = nil")
    L.append("    let shp = 0")
    L.append("    let kind_name = \"" .. cn .. "\"")
    L.append("    func _up(self, t):")
    for an in ANCS[info.cls.qname]:
        L.append("        if t == \"" .. an.sname .. "\":")
        L.append("            return _f." .. cname(modname, [info.cls.qname]) .. "_as_" .. an.sname .. "(self.h)")
    L.append("        return self.h")
    L.append("    func init(self, ...a):")
    L.append("        if len(a) == 3 and a[0] == _ADOPT:")
    L.append("            self.h = a[1]")
    L.append("            self.own = a[2]")
    L.append("            if self.own:")
    L.append("                _own(self, _f." .. cname(modname, [info.cls.qname]) .. "_delete, self.h)")
    L.append("            return")
    if len(info.ctors) == 0:
        L.append("        throw error(\"TypeError\", \"" .. cn .. " cannot be constructed from Sprint\")")
    else:
        let sigs = info.ctors.map(w => "[" .. w.args.map(c => "\"" .. kind_of(c) .. "\"").join(", ") .. "]")
        L.append("        let k = _pick(a, [" .. sigs.join(", ") .. "])")
        for k in range(len(info.ctors)):
            let w = info.ctors[k]
            let ex = []
            for j in range(len(w.args)):
                ex.append("a[" .. to_string(j) .. "]")
            L.append("        " .. ("if" if k == 0 else "elif") .. " k == " .. to_string(k) .. ":")
            let cs = prep_args(L, w.args, ex, "            ")
            L.append("            self.h = _f." .. w.name .. "(" .. cs.join(", ") .. ")")
            flush_post(L, "            ")
            L.append("            _check()")
        L.append("        self.own = true")
        L.append("        _own(self, _f." .. cname(modname, [info.cls.qname]) .. "_delete, self.h)")
    L.append("    func close(self):")
    L.append("        if self.tok != nil and self.tok.live:")
    L.append("            self.tok.live = false")
    L.append("            self.tok.del(self.tok.p)")
    L.append("        self.h = 0")
    L.append("        self.shp = 0")
    L.append("        self.own = false")
    L.append("    # a shared_ptr<" .. cn .. "> from this object: the Sprint object's own C++ object (or a borrowed one) is put under shared ownership")
    L.append("    func _share(self):")
    L.append("        if self.shp == 0 and self.h != 0:")
    L.append("            if self.own and self.tok != nil and self.tok.live:")
    L.append("                self.tok.live = false")
    L.append("                self.shp = _f." .. cname(modname, [info.cls.qname]) .. "_share(self.h)")
    L.append("                self.own = false")
    L.append("            else:")
    L.append("                self.shp = _f." .. cname(modname, [info.cls.qname]) .. "_share_borrowed(self.h)")
    L.append("            _own(self, _f." .. cname(modname, [info.cls.qname]) .. "_unshare, self.shp)")
    L.append("        return self.shp")
    L.append("    # a unique_ptr<" .. cn .. "> parameter takes the C++ object away from this one")
    L.append("    func _give(self):")
    L.append("        let h = self.h")
    L.append("        if self.tok != nil:")
    L.append("            self.tok.live = false")
    L.append("        self.h = 0")
    L.append("        self.own = false")
    L.append("        return h")
    L.append("    func addr(self):")
    L.append("        return self.h")
    # methods, grouped by name
    let order = []
    let groups = {}
    for w in info.methods:
        if not has(groups, w.f.name):
            groups[w.f.name] = []
            order.append(w.f.name)
        groups[w.f.name].append(w)
    for nm in order:
        let g = groups[nm]
        if len(g) == 1:
            let w = g[0]
            L.append("    func " .. nm .. "(" .. pyparams(w, true).join(", ") .. "):")
            emit_call_body(L, w, 8, "self")
        else:
            L.append("    func " .. nm .. "(self, ...a):")
            let sigs = g.map(w => "[" .. w.args.map(c => "\"" .. kind_of(c) .. "\"").join(", ") .. "]")
            L.append("        let k = _pick(a, [" .. sigs.join(", ") .. "])")
            for k in range(len(g)):
                let w = g[k]
                L.append("        " .. ("if" if k == 0 else "elif") .. " k == " .. to_string(k) .. ":")
                let cs = ["self.h"]
                let ex = []
                for j in range(len(w.args)):
                    ex.append("a[" .. to_string(j) .. "]")
                for c in prep_args(L, w.args, ex, "            "):
                    cs.append(c)
                L.append("            let r = _f." .. w.name .. "(" .. cs.join(", ") .. ")")
                flush_post(L, "            ")
                L.append("            _check()")
                if w.rt == "void":
                    L.append("            return nil")
                else:
                    L.append("            return " .. conv_ret(w.ret, "r"))
    # public data members: x.field / x.field = v ; operators: the hooks of the arithmetic operators
    let getters = []
    let setters = []
    for w in info.methods:
        if w.f.field == "get":
            getters.append(w.f.cxx)
        elif w.f.field == "set":
            setters.append(w.f.cxx)
    if len(getters) > 0:
        L.append("    func __get(self, name):")
        for g in getters:
            L.append("        if name == \"" .. g .. "\":")
            L.append("            return self.get_" .. g .. "()")
        L.append("        throw error(\"NameError\", \"" .. cn .. " has no member '\" .. to_string(name) .. \"'\")")
        L.append("    func __set(self, name, v):")
        for g in setters:
            L.append("        if name == \"" .. g .. "\":")
            L.append("            self.set_" .. g .. "(v)")
            L.append("            return")
        L.append("        throw error(\"NameError\", \"" .. cn .. " has no writable member '\" .. to_string(name) .. \"'\")")
    let hooked = []
    for nm in order:
        let hk = groups[nm][0].f.hook
        if hk != nil and not hooked.contains(hk):
            hooked.append(hk)
            L.append("    func " .. hk .. "(self, a0):")
            L.append("        return self." .. nm .. "(a0)")
    L.append("")
    L.append("_cls[\"" .. cn .. "\"] = " .. cn)
    L.append("")
    # statics become Class_name functions
    for w in info.statics:
        L.append("export func " .. cn .. "_" .. w.f.name .. "(" .. pyparams(w, false).join(", ") .. "):")
        emit_call_body(L, w, 4, nil)
        L.append("")
    # extra constructors (same arity ambiguity is resolved by types in init)
    return

main()
