# luafront: translates Lua 5.1 / LuaJIT source to Sprint source (used by the `lua` module; the result runs on the natives of _lua).
#
# translate(source, name, as_function) -> [sprint source, line map]: line i of the result came from Lua line map[i - 1].
# Locals get unique names, globals are entries of the table G. A call's several values travel as an array; wherever one value is wanted
# the call is wrapped in L.one, unless the called function is known to give one. A failing t[k] looks at the metatable (L.miss).
import _lua as L

const KEYWORDS = {"and": true, "break": true, "do": true, "else": true, "elseif": true, "end": true, "false": true, "for": true, "function": true,
    "goto": true, "if": true, "in": true, "local": true, "nil": true, "not": true, "or": true, "repeat": true, "return": true, "then": true,
    "true": true, "until": true, "while": true}
const PREC = {"or": [1, 1], "and": [2, 2], "<": [3, 3], ">": [3, 3], "<=": [3, 3], ">=": [3, 3], "~=": [3, 3], "==": [3, 3], "..": [9, 8],
    "+": [10, 10], "-": [10, 10], "*": [11, 11], "/": [11, 11], "%": [11, 11], "^": [14, 13]}
# library functions called directly: [code, least arguments, most arguments (-1: any), 1 when the result may be several values]
const STD = {"type": ["L.type", 1, 1, 0], "tostring": ["L.tostring", 1, 1, 0], "tonumber": ["L.tonumber", 1, 2, 0], "unpack": ["L.unpack", 1, 3, 2],
    "table.unpack": ["L.unpack", 1, 3, 2],
    "next": ["L.next", 1, 2, 1], "rawget": ["L.rawget", 2, 2, 0], "rawset": ["L.rawset", 3, 3, 0], "rawequal": ["L.rawequal", 2, 2, 0],
    "setmetatable": ["L.setmetatable", 2, 2, 0], "getmetatable": ["L.getmetatable", 1, 1, 0],
    "math.floor": ["L.ifloor", 1, 1, 0], "math.ceil": ["L.iceil", 1, 1, 0], "math.abs": ["M.abs", 1, 1, 0], "math.sqrt": ["M.sqrt", 1, 1, 0],
    "math.sin": ["M.sin", 1, 1, 0], "math.cos": ["M.cos", 1, 1, 0], "math.tan": ["M.tan", 1, 1, 0], "math.exp": ["M.exp", 1, 1, 0],
    "math.atan": ["M.atan", 1, 1, 0], "math.atan2": ["M.atan2", 2, 2, 0], "math.max": ["M.max", 2, -1, 0], "math.min": ["M.min", 2, -1, 0],
    "math.fmod": ["L.fmod", 2, 2, 0],
    "table.insert": ["L.insert", 2, 3, 0], "table.remove": ["L.remove", 1, 2, 0], "table.concat": ["L.concat", 1, 4, 0], "table.sort": ["L.sort", 1, 2, 0],
    "string.sub": ["L.sub", 2, 3, 0], "string.byte": ["L.byte", 1, 3, 1], "string.char": ["L.char", 0, -1, 0], "string.upper": ["L.upper", 1, 1, 0],
    "string.lower": ["L.lower", 1, 1, 0], "string.reverse": ["L.reverse", 1, 1, 0], "string.rep": ["L.rep", 2, 3, 0], "string.find": ["L.find", 2, 4, 1],
    "string.match": ["L.match", 2, 3, 1], "string.gsub": ["L.gsub", 3, 4, 1], "string.format": ["L.format", 1, -1, 0], "string.len": ["L.len", 1, 1, 0],
    "bit.band": ["L.band", 1, -1, 0], "bit.bor": ["L.bor", 1, -1, 0], "bit.bxor": ["L.bxor", 1, -1, 0], "bit.bnot": ["L.bnot", 1, 1, 0],
    "bit.lshift": ["L.lshift", 2, 2, 0], "bit.rshift": ["L.rshift", 2, 2, 0], "bit.arshift": ["L.arshift", 2, 2, 0], "bit.tobit": ["L.tobit", 1, 1, 0],
    "bit.rol": ["L.rol", 2, 2, 0], "bit.ror": ["L.ror", 2, 2, 0], "bit.bswap": ["L.bswap", 1, 1, 0], "bit.tohex": ["L.tohex", 1, 2, 0]}
# library functions that never give more than one value, called through their table
const SINGLE = {"math.random": true, "os.time": true, "os.clock": true, "os.date": true, "math.log": true, "math.asin": true, "math.acos": true, "math.pow": true}

class N:
    let k = ""
    let line = 0
    let a = nil
    let b = nil
    let c = nil
    let d = nil
    let e = nil
    func init(self, k, line, a = nil, b = nil, c = nil, d = nil, e = nil):
        self.k = k
        self.line = line
        self.a = a
        self.b = b
        self.c = c
        self.d = d
        self.e = e

# a local variable: `set` when assigned after its declaration, `fun` the function it always holds, `val` the expression it always holds
class Var:
    let name = ""
    let set = false
    let fun = nil
    let val = nil
    let int = false
    let fl = false      # holds fractions (class Floats)
    let num = false     # the variable of a numeric `for`
    let el = false      # a table with fractions in it
    let key = false     # t[v] is there
    let par = false     # a parameter
    let want = false    # ... whose value goes to a place that holds fractions
    func init(self, name):
        self.name = name

class Fun:
    let id = 0
    let name = ""
    let params = []
    let vararg = false
    let body = nil
    let rets = []       # the expression lists of its return statements
    let multi = false
    let jumps = false   # has a goto
    let fl = false      # gives fractions (class Floats)
    let more = []       # the values after the first: a Var for each
    func init(self, id, name):
        self.id = id
        self.name = name
        self.params = []
        self.rets = []
        self.more = []

func as_key(e):     # the variables in t[e] are integers, most likely
    if e.k == "loc":
        e.a.key = true
    elif e.k == "bin" and (e.a == "+" or e.a == "-" or e.a == "*"):
        as_key(e.b)
        as_key(e.c)
    return e

func syntax_error(name, line, msg):   # the message already names the place
    let m = f"{name}:{line}: {msg}"
    throw error("LuaSyntax", m)

func is_name(c):
    return (c >= 97 and c <= 122) or (c >= 65 and c <= 90) or c == 95 or (c >= 48 and c <= 57) or c >= 128
func is_digit(c):
    return c >= 48 and c <= 57
func hexval(c):
    if c >= 48 and c <= 57:
        return c - 48
    let l = c | 32
    return l - 87 if l >= 97 and l <= 102 else -1

# -> [kinds, values, lines]; kinds: "name", "num", "str", "eof" or the operator / keyword itself
func lex(src, name):
    let ks = []
    let vs = []
    let ls = []
    let n = L.size(src)
    let i = 0
    let line = 1
    func at(j):
        return src[j] if j < n else 0
    # the end of a long bracket that opens at j ("[[", "[==["): [start of the text, end of the text, position behind it] or nil
    func long(j):
        let e = j + 1
        while at(e) == 61:
            e += 1
        if at(e) != 91:
            return nil
        let level = e - j - 1
        let close = L.cat("]", L.rep("=", level), "]")
        let p = src.find(close, e + 1)
        if p < 0:
            syntax_error(name, line, "unfinished long string/comment")
        return [e + 1, p, p + level + 2]
    if at(0) == 35:
        while i < n and src[i] != 10:
            i += 1
    if at(0) == 0xEF and at(1) == 0xBB:
        i = 3
    let names = {" name": "name", " num": "num", " str": "str"}
    for w in KEYWORDS:
        names[w] = true
    while true:
        let at_ = L.scan(src, i, line, [ks, vs, ls], names)
        i = at_[0]
        line = at_[1]
        if i >= n:
            break
        let c = src[i]
        if c == 10:
            line += 1
            i += 1
        elif c == 32 or c == 9 or c == 13 or c == 12 or c == 11:
            i += 1
        elif c == 45 and at(i + 1) == 45:
            let lb = long(i + 2) if at(i + 2) == 91 else nil
            if lb != nil:
                for q in range(i, lb[2]):
                    if src[q] == 10:
                        line += 1
                i = lb[2]
            else:
                while i < n and src[i] != 10:
                    i += 1
        elif is_digit(c) or (c == 46 and is_digit(at(i + 1))):
            let s = i
            if c == 48 and (at(i + 1) | 32) == 120:
                i += 2
                while is_name(at(i)) or at(i) == 46 or ((at(i) == 43 or at(i) == 45) and (src[i - 1] | 32) == 112):
                    i += 1
            else:
                while is_name(at(i)) or at(i) == 46 or ((at(i) == 43 or at(i) == 45) and (src[i - 1] | 32) == 101):
                    i += 1
            ks.append("num")
            vs.append(number(src.slice(s, i), name, line))
            ls.append(line)
        elif is_name(c):
            let s = i
            while is_name(at(i)):
                i += 1
            let w = src.slice(s, i)
            ks.append(w if KEYWORDS[w] else "name")
            vs.append(w)
            ls.append(line)
        elif c == 34 or c == 39:
            let start = line
            let parts = []
            i += 1
            let s = i
            while true:
                if i >= n or src[i] == 10:
                    syntax_error(name, line, "unfinished string")
                let d = src[i]
                if d == c:
                    break
                if d != 92:
                    i += 1
                    continue
                if i > s:
                    parts.append(src.slice(s, i))
                let x = at(i + 1)
                i += 2
                match x:
                    case 110:
                        parts.append("\n")
                    case 116:
                        parts.append("\t")
                    case 114:
                        parts.append("\r")
                    case 97:
                        parts.append(L.char(7))
                    case 98:
                        parts.append(L.char(8))
                    case 102:
                        parts.append(L.char(12))
                    case 118:
                        parts.append(L.char(11))
                    case 10:
                        parts.append("\n")
                        line += 1
                    case 120:
                        let h = hexval(at(i)) * 16 + hexval(at(i + 1))
                        if hexval(at(i)) < 0 or hexval(at(i + 1)) < 0:
                            syntax_error(name, line, "invalid escape sequence")
                        parts.append(L.char(h))
                        i += 2
                    case 122:
                        while at(i) == 32 or at(i) == 10 or at(i) == 9 or at(i) == 13:
                            if at(i) == 10:
                                line += 1
                            i += 1
                    case _:
                        if is_digit(x):
                            let v = x - 48
                            let k = 0
                            while k < 2 and is_digit(at(i)):
                                v = v * 10 + at(i) - 48
                                i += 1
                                k += 1
                            if v > 255:
                                syntax_error(name, line, "escape sequence too large")
                            parts.append(L.char(v))
                        else:
                            parts.append(L.char(x))
                s = i
            if i > s:
                parts.append(src.slice(s, i))
            i += 1
            ks.append("str")
            vs.append(parts[0] if len(parts) == 1 else parts.join(""))
            ls.append(start)
        elif c == 91 and (at(i + 1) == 91 or at(i + 1) == 61) and (at(i + 1) == 91 or long(i) != nil):
            let lb = long(i)
            let s = lb[0]
            if at(s) == 13:
                s += 1
            if at(s) == 10:
                s += 1
            ks.append("str")
            vs.append(src.slice(s, lb[1]))
            ls.append(line)
            for q in range(i, lb[2]):
                if src[q] == 10:
                    line += 1
            i = lb[2]
        else:
            let w = ""
            if c == 46:
                w = "..." if at(i + 1) == 46 and at(i + 2) == 46 else ".." if at(i + 1) == 46 else "."
            elif (c == 61 or c == 126 or c == 60 or c == 62) and at(i + 1) == 61:
                w = src.slice(i, i + 2)
            elif c == 58 and at(i + 1) == 58:
                w = "::"
            elif L.find("+-*/%^#=<>(){}[];:,", L.char(c), 1, true) != nil:
                w = L.char(c)
            else:
                syntax_error(name, line, f"unexpected symbol near '{L.char(c)}'")
            i += L.size(w)
            ks.append(w)
            vs.append(w)
            ls.append(line)
    ks.append("eof")
    vs.append("<eof>")
    ls.append(line)
    return [ks, vs, ls]

# a numeral as Sprint writes it
func number(t, name, line):
    let s = L.lower(t)
    if s.ends_with("ull"):
        s = s.slice(0, len(s) - 3)
    elif s.ends_with("ll"):
        s = s.slice(0, len(s) - 2)
    let v = L.tonumber(s)
    if v == nil:
        syntax_error(name, line, f"malformed number near '{t}'")
    if type(v) == "int":
        return to_string(v) if v <= 9007199254740992 else f"{to_string(v)}.0"
    if s.starts_with("0x"):
        return L.format("%.17g", v)
    if s.starts_with("."):
        s = f"0{s}"
    let e = s.find("e")
    let m = s if e < 0 else s.slice(0, e)
    if m.ends_with("."):
        m = f"{m}0"
    elif m.find(".") < 0:
        m = f"{m}.0"
    return m if e < 0 else f"{m}{s.slice(e, len(s))}"

func clean(name):
    let r = L.gsub(name, "[^%w_]", "_")[0]
    return r if L.size(r) < 40 else L.sub(r, 1, 40)

# A large factor is written as a float: the product may pass 2^53, from where on Lua's numbers are rounded and Sprint's integers are not (home-made
# random numbers, x * 1103515245 + 12345, depend on it). A local variable that starts with such a number counts as well.
func as_float(n):
    let x = n
    while x.k == "par":
        x = x.a
    if x.k == "loc" and x.a.val != nil:
        x = x.a.val
    if x.k == "num" and len(x.a) >= 8 and L.find(x.a, "^%-?%d+$") != nil and (len(x.a) > 9 or to_int(x.a) >= 16777216 or to_int(x.a) <= -16777216):
        x.a = f"{x.a}.0"

# Every number of Lua is a float; here an integer literal is an integer. A variable that starts as 0 and holds fractions later would change its type on
# the way, which is what compiled code likes least. So the places that hold fractions are looked for - variables, fields (by name), the elements of
# tables, what functions take and give - and integer literals that go to such a place are written as floats. It is the same number either way.
const FLOATS = {"math.sqrt": true, "math.sin": true, "math.cos": true, "math.tan": true, "math.asin": true, "math.acos": true, "math.atan": true, "math.atan2": true, "math.exp": true,
    "math.log": true, "math.pow": true, "math.rad": true, "math.deg": true, "math.pi": true, "math.huge": true, "os.clock": true, "love.timer.getDelta": true, "love.timer.getTime": true}
class Floats:
    let facts = []      # [place, expression]: a Var, a Fun, the name of a field, or [table expression]
    let nums = []       # the same with an integer literal
    let calls = []
    let funs = {}       # by the name of the field they are kept in
    let fields = {}     # the names of fields that hold fractions
    let lists = {}      # and of those that hold tables with fractions
    let more = false
    func init(self):
        self.facts = []
        self.nums = []
        self.calls = []
        self.funs = {}
        self.fields = {}
        self.lists = {}
    func add(self, t, e):
        let k = e.k
        if k == "num" and not self.is_fl(e):
            self.nums.append([t, e])
        elif k != "str" and k != "nil" and k != "true" and k != "false" and k != "fn":
            self.facts.append([t, e])
    func holds(self, t):    # does the place hold fractions?
        return self.fields[t] ?? false if type(t) == "string" else self.elems(t[0]) if type(t) == "array" else t.fl
    func put(self, t, e):   # t = e
        if t.k == "loc":
            self.add(t.a, e)
        elif t.k == "idx" and t.b.k == "str":
            self.add(t.b.a, e)
            if e.k == "fn":
                self.funs[t.b.a] = (self.funs[t.b.a] ?? [])
                self.funs[t.b.a].append(e.a)
        elif t.k == "idx":
            self.add([t.a], e)
    func path(self, e):     # "math.sin" of an expression
        if e.k == "glob":
            return e.a
        if e.k == "loc" and not e.a.set and e.a.val != nil and (e.a.val.k == "idx" or e.a.val.k == "glob"):
            return self.path(e.a.val)
        if e.k == "idx" and e.b.k == "str" and (e.a.k == "glob" or e.a.k == "idx"):
            let p = self.path(e.a)
            return f"{p}.{e.b.a}" if p != nil else nil
        return nil
    func is_fl(self, e):
        match e.k:
            case "num":
                return e.a.find(".") >= 0 and not e.a.ends_with(".0")
            case "loc":
                return e.a.fl
            case "par":
                return self.is_fl(e.a)
            case "un":
                return e.a == "-" and self.is_fl(e.b)
            case "bin":
                if e.a == "/":
                    return true
                if e.a == "+" or e.a == "-" or e.a == "*" or e.a == "%" or e.a == "^" or e.a == "or":
                    return self.is_fl(e.b) or self.is_fl(e.c)
                return e.a == "and" and self.is_fl(e.c)
            case "idx":
                if e.b.k == "str":
                    return self.fields[e.b.a] ?? FLOATS[self.path(e) ?? ""] ?? false
                return self.elems(e.a)
            case "call":
                if e.a.k == "loc" and e.a.a.fun != nil:
                    return e.a.a.fun.fl
                let p = self.path(e.a)
                if p != nil and (FLOATS[p] or (p == "math.random" and len(e.b) == 0)):
                    return true
                if (p == "math.max" or p == "math.min" or p == "math.abs" or p == "math.fmod") and len(e.b) > 0:
                    return self.is_fl(e.b[0]) or self.is_fl(e.b[len(e.b) - 1])
                return e.a.k == "idx" and e.a.b.k == "str" and self.gives(e.a.b.a)
            case "meth":
                return self.gives(e.b)
            case "nth":
                for f in self.called(e.a):
                    if e.b <= len(f.more) and f.more[e.b - 1].fl:
                        return true
                return false
            case _:
                return false
    func called(self, e):   # the functions a call may enter
        if e.k == "meth":
            return self.funs[e.b] ?? []
        if e.k == "call" and e.a.k == "loc":
            return [e.a.a.fun] if e.a.a.fun != nil else []
        return (self.funs[e.a.b.a] ?? []) if e.k == "call" and e.a.k == "idx" and e.a.b.k == "str" else []
    func rest(self, ts, es):    # the places that take the later values of the last call
        let n = len(es)
        if n > 0 and n < len(ts) and (es[n - 1].k == "call" or es[n - 1].k == "meth"):
            for i in range(n, len(ts)):
                let e = N("nth", 0, es[n - 1], i - n + 1)
                if ts[i] is Var:
                    self.add(ts[i], e)
                else:
                    self.put(ts[i], e)
    func gave(self, f, es):     # return es
        for i, e in es:
            if i == 0:
                self.add(f, e)
            else:
                while len(f.more) < i:
                    f.more.append(Var("value"))
                self.add(f.more[i - 1], e)
    func gives(self, name):
        for f in self.funs[name] ?? []:
            if f.fl:
                return true
        return false
    func elems(self, e):    # has the table fractions in it?
        if e.k == "loc":
            return e.a.el
        if e.k == "idx":
            return (self.lists[e.b.a] ?? false) if e.b.k == "str" else self.elems(e.a)
        if e.k == "tab":
            for it in e.a:
                if (it[0] == nil or it[0].k != "str") and self.is_fl(it[1]):
                    return true
        return false
    func mark(self, t):     # the elements of the table t are fractions
        if t.k == "loc" and not t.a.el:
            t.a.el = true
            self.more = true
        elif t.k == "idx" and t.b.k == "str":
            if not self.lists[t.b.a]:
                self.lists[t.b.a] = true
                self.more = true
        elif t.k == "idx":
            self.mark(t.a)
    func solve(self):
        for c in self.calls:    # what a function is called with goes to its parameters
            let fs = nil
            let at = 0
            if c.k == "meth":
                fs = self.funs[c.b]
                at = 1
            elif c.a.k == "loc" and c.a.a.fun != nil:
                fs = [c.a.a.fun]
            elif c.a.k == "idx" and c.a.b.k == "str":
                fs = self.funs[c.a.b.a]
            let args = c.c if c.k == "meth" else c.b
            for f in fs ?? []:
                for i, x in args:
                    if i + at < len(f.params):
                        self.add(f.params[i + at], x)
        for _ in range(8):
            self.more = false
            for x in self.facts:
                let t = x[0]
                let e = x[1]
                if type(t) == "string":
                    if not (self.fields[t] ?? false) and self.is_fl(e):
                        self.fields[t] = true
                        self.more = true
                    if not self.lists[t] and self.elems(e):
                        self.lists[t] = true
                        self.more = true
                elif type(t) == "array":
                    if self.is_fl(e) or self.elems(e):
                        self.mark(t[0])
                else:
                    if not t.fl and self.is_fl(e):
                        t.fl = true
                        self.more = true
                    if t is Var and not t.el and self.elems(e):
                        t.el = true
                        self.more = true
            if not self.more:
                break
        for f in self.calls:
            for g in self.called(f):
                for v in g.params:
                    v.par = true
        for _ in range(4):
            self.more = false
            for x in self.facts:
                if self.holds(x[0]) or (x[0] is Var and x[0].want):
                    self.wants(x[1])
            if not self.more:
                break
        for x in self.nums:
            if self.holds(x[0]) or (x[0] is Var and x[0].want):
                self.write(x[1])
        for x in self.facts:
            let t = x[0]
            if self.holds(t) or (t is Var and t.want):
                self.write(x[1])
            if x[1].k == "tab" and ((self.lists[t] ?? false) if type(t) == "string" else self.elems(t[0]) if type(t) == "array" else t is Var and t.el):
                for it in x[1].a:
                    if it[0] == nil or it[0].k != "str":
                        self.write(it[1])
    func wants(self, e):    # the parameters e is made of
        match e.k:
            case "loc":
                if e.a.par and not e.a.fl and not e.a.key and not e.a.want:
                    e.a.want = true
                    self.more = true
            case "par":
                self.wants(e.a)
            case "un":
                if e.a == "-":
                    self.wants(e.b)
            case "bin":
                if e.a == "or":
                    self.wants(e.b)
                    self.wants(e.c)
                elif e.a == "and":
                    self.wants(e.c)
            case _:
                pass
    func write(self, e):    # an integer literal as a float
        match e.k:
            case "num":
                if L.find(e.a, "^%-?%d+$") != nil:
                    e.a = f"{e.a}.0"
            case "loc":         # the variable of a loop: certainly a number
                if e.a.num and not e.a.set and not e.a.fl:
                    e.b = N("loc", e.line, e.a)
                    e.c = N("num", e.line, "0.0")
                    e.k = "bin"
                    e.a = "+"
            case "par":
                self.write(e.a)
            case "un":
                if e.a == "-":
                    self.write(e.b)
            case "bin":
                if e.a == "or":
                    self.write(e.b)
                    self.write(e.c)
                elif e.a == "and":
                    self.write(e.c)
                elif e.a == "+" or e.a == "-" or e.a == "*" or e.a == "%":   # i * 5 as i * 5.0
                    if e.c.k == "num":
                        self.write(e.c)
                    elif e.b.k == "num":
                        self.write(e.b)
            case _:
                pass

class Parser:
    let fl = nil
    let ks = []
    let vs = []
    let ls = []
    let p = 0
    let name = ""
    let scopes = []
    let funs = []
    let fs = nil
    let count = 0
    let gset = {}
    func init(self, src, name):
        let t = lex(src, name)
        self.ks = t[0]
        self.vs = t[1]
        self.ls = t[2]
        self.name = name
        self.fl = Floats()
        self.gset = {}
        self.scopes = []
        self.funs = []
    func fail(self, what):
        let v = self.vs[self.p]
        syntax_error(self.name, self.ls[self.p], f"{what} near '{v}'")
    func take(self, k):
        if self.ks[self.p] != k:
            return false
        self.p += 1
        return true
    func need(self, k):
        if self.ks[self.p] != k:
            self.fail(f"'{k}' expected")
        self.p += 1
    func ident(self):
        if self.ks[self.p] != "name":
            if self.ks[self.p] == "goto":   # an ordinary name in Lua 5.1
                self.p += 1
                return "goto"
            self.fail("<name> expected")
        self.p += 1
        return self.vs[self.p - 1]
    func declare(self, name):
        self.count += 1
        let v = Var(f"{clean(name)}_{self.count}")
        self.scopes[len(self.scopes) - 1][name] = v
        return v
    func lookup(self, name):
        let i = len(self.scopes) - 1
        while i >= 0:
            let v = self.scopes[i][name]
            if v != nil:
                return v
            i -= 1
        return nil
    func function(self, name, method = false):
        let line = self.ls[self.p]
        let outer = self.fs
        self.count += 1
        let f = Fun(self.count, f"{clean(name)}_{self.count}")
        self.funs.append(f)
        self.fs = f
        self.scopes.append({})
        if method:
            f.params.append(self.declare("self"))
        self.need("(")
        if not self.take(")"):
            while true:
                if self.take("..."):
                    f.vararg = true
                    break
                f.params.append(self.declare(self.ident()))
                if not self.take(","):
                    break
            self.need(")")
        f.body = self.block()
        self.scopes.pop()
        self.need("end")
        self.fs = outer
        return N("fn", line, f)
    func chunk(self):
        let f = Fun(0, "main")
        f.vararg = true
        self.funs.append(f)
        self.fs = f
        f.body = self.block()
        if self.ks[self.p] != "eof":
            self.fail("'<eof>' expected")
        return f
    func block(self):
        self.scopes.append({})
        let out = self.stats()
        self.scopes.pop()
        return out
    func stats(self):
        let out = []
        while true:
            let k = self.ks[self.p]
            if k == "eof" or k == "end" or k == "else" or k == "elseif" or k == "until":
                return out
            if k == ";":
                self.p += 1
                continue
            let s = self.statement(k)
            if s != nil:
                out.append(s)
            if k == "return":
                self.take(";")
                let q = self.ks[self.p]
                if q != "eof" and q != "end" and q != "else" and q != "elseif" and q != "until":
                    self.fail("'<eof>' expected")
                return out
    func names(self, first):
        let r = [first]
        while self.take(","):
            r.append(self.ident())
        return r
    func exprs(self):
        let r = [self.expr(0)]
        while self.take(","):
            r.append(self.expr(0))
        return r
    func statement(self, k):
        let line = self.ls[self.p]
        match k:
            case "local":
                self.p += 1
                if self.take("function"):
                    let name = self.ident()
                    let v = self.declare(name)
                    let f = self.function(name)
                    v.fun = f.a
                    return N("lfunc", line, v, f)
                let ns = [self.ident()]
                self.attrib()
                while self.take(","):
                    ns.append(self.ident())
                    self.attrib()
                let es = []
                if self.take("="):
                    if self.ks[self.p] == "function":
                        self.p += 1
                        es = [self.function(ns[0])]
                        if self.take(","):
                            es.extend(self.exprs())
                    else:
                        es = self.exprs()
                let vars = [self.declare(x) for x in ns]
                for i, v in vars:
                    if i < len(es):
                        if es[i].k == "fn":
                            v.fun = es[i].a
                        else:
                            v.val = es[i]
                        self.fl.add(v, es[i])
                self.fl.rest(vars, es)
                return N("local", line, vars, es)
            case "if":
                self.p += 1
                let conds = [self.expr(0)]
                self.need("then")
                let blocks = [self.block()]
                let rest = nil
                while true:
                    if self.take("elseif"):
                        conds.append(self.expr(0))
                        self.need("then")
                        blocks.append(self.block())
                    elif self.take("else"):
                        rest = self.block()
                        self.need("end")
                        break
                    else:
                        self.need("end")
                        break
                return N("if", line, conds, blocks, rest)
            case "while":
                self.p += 1
                let c = self.expr(0)
                self.need("do")
                let b = self.block()
                self.need("end")
                return N("while", line, c, b)
            case "do":
                self.p += 1
                let b = self.block()
                self.need("end")
                return N("do", line, b)
            case "for":
                self.p += 1
                let first = self.ident()
                if self.take("="):
                    let a = self.expr(0)
                    self.need(",")
                    let b = self.expr(0)
                    let c = self.expr(0) if self.take(",") else nil
                    self.need("do")
                    self.scopes.append({})
                    let v = self.declare(first)
                    v.num = true
                    let body = self.block()
                    self.scopes.pop()
                    self.need("end")
                    self.fl.add(v, a)
                    if c != nil:
                        self.fl.add(v, c)
                    return N("for", line, v, a, b, c, body)
                let ns = self.names(first)
                self.need("in")
                let es = self.exprs()
                self.need("do")
                self.scopes.append({})
                let vars = [self.declare(x) for x in ns]
                let body = self.block()
                self.scopes.pop()
                self.need("end")
                return N("in", line, vars, es, body)
            case "repeat":
                self.p += 1
                self.scopes.append({})
                let b = self.stats()
                self.need("until")
                let c = self.expr(0)
                self.scopes.pop()
                return N("repeat", line, b, c)
            case "function":
                self.p += 1
                let name = self.ident()
                let target = self.variable(name, line)
                let method = false
                while self.ks[self.p] == "." or self.ks[self.p] == ":":
                    method = self.ks[self.p] == ":"
                    self.p += 1
                    let key = self.ident()
                    name = f"{name}_{key}"
                    target = N("idx", line, target, N("str", line, key))
                    if method:
                        break
                let f = self.function(name, method)
                self.assigned(target)
                self.fl.put(target, f)
                return N("set", line, [target], [f])
            case "return":
                self.p += 1
                let q = self.ks[self.p]
                let es = []
                if q != "eof" and q != "end" and q != "else" and q != "elseif" and q != "until" and q != ";":
                    es = self.exprs()
                self.fs.rets.append(es)
                self.fl.gave(self.fs, es)
                return N("ret", line, es)
            case "break":
                self.p += 1
                return N("break", line)
            case "::":
                self.p += 1
                let name = self.ident()
                self.need("::")
                return N("label", line, name)
            case "goto":
                if self.ks[self.p + 1] == "name":
                    self.p += 1
                    self.fs.jumps = true
                    return N("goto", line, self.ident())
            case _:
                pass
        let e = self.suffixed()
        if self.ks[self.p] == "=" or self.ks[self.p] == ",":
            let targets = [e]
            while self.take(","):
                targets.append(self.suffixed())
            self.need("=")
            let es = self.exprs()
            for t in targets:
                if t.k != "loc" and t.k != "glob" and t.k != "idx":
                    self.fail("cannot assign")
                self.assigned(t)
            for i, t in targets:
                if i < len(es):
                    self.fl.put(t, es[i])
            self.fl.rest(targets, es)
            return N("set", line, targets, es)
        if e.k != "call" and e.k != "meth":
            self.fail("syntax error")
        return N("call", line, e)
    func attrib(self):   # <const>, <close> of later Lua versions
        if self.take("<"):
            self.ident()
            self.need(">")
    func assigned(self, t):
        if t.k == "loc":
            t.a.set = true
        elif t.k == "glob":
            self.gset[t.a] = true
        elif t.a.k == "glob" and t.b.k == "str":
            self.gset[f"{t.a.a}.{t.b.a}"] = true
    func variable(self, name, line):
        let v = self.lookup(name)
        return N("loc", line, v) if v != nil else N("glob", line, name)
    func suffixed(self):
        let line = self.ls[self.p]
        let e = nil
        if self.take("("):
            e = self.expr(0)
            self.need(")")
            if e.k == "call" or e.k == "meth" or e.k == "va":
                e = N("par", line, e)
        else:
            if self.ks[self.p] != "name" and self.ks[self.p] != "goto":
                self.fail("unexpected symbol")
            e = self.variable(self.ident(), line)
        while true:
            let k = self.ks[self.p]
            line = self.ls[self.p]
            if k == ".":
                self.p += 1
                e = N("idx", line, e, N("str", line, self.ident()))
            elif k == "[":
                self.p += 1
                e = N("idx", line, e, as_key(self.expr(0)))
                self.need("]")
            elif k == ":":
                self.p += 1
                let m = self.ident()
                e = N("meth", line, e, m, self.args())
                self.fl.calls.append(e)
            elif k == "(" or k == "str" or k == "{":
                e = N("call", line, e, self.args())
                self.fl.calls.append(e)
            else:
                return e
    func args(self):
        let k = self.ks[self.p]
        if k == "str":
            self.p += 1
            return [N("str", self.ls[self.p - 1], self.vs[self.p - 1])]
        if k == "{":
            return [self.table()]
        self.need("(")
        if self.take(")"):
            return []
        let r = self.exprs()
        self.need(")")
        return r
    func table(self):
        let line = self.ls[self.p]
        let items = []
        self.need("{")
        while not self.take("}"):
            let k = self.ks[self.p]
            if k == "name" and self.ks[self.p + 1] == "=":
                let key = N("str", line, self.ident())
                self.p += 1
                items.append([key, self.named(key.a)])
                self.fl.put(N("idx", line, key, key), items[len(items) - 1][1])
            elif k == "[":
                self.p += 1
                let key = self.expr(0)
                self.need("]")
                self.need("=")
                items.append([key, self.expr(0)])
            else:
                items.append([nil, self.expr(0)])
            if not self.take(",") and not self.take(";"):
                self.need("}")
                break
        return N("tab", line, items)
    func named(self, name):   # an expression; a function in it is called `name` in traces
        if self.ks[self.p] == "function":
            self.p += 1
            return self.function(name)
        return self.expr(0)
    func simple(self):
        let k = self.ks[self.p]
        let line = self.ls[self.p]
        match k:
            case "num" | "str":
                self.p += 1
                return N(k, line, self.vs[self.p - 1])
            case "nil" | "true" | "false":
                self.p += 1
                return N(k, line)
            case "...":
                self.p += 1
                if not self.fs.vararg:
                    self.fail("cannot use '...' outside a vararg function")
                return N("va", line, self.fs)
            case "function":
                self.p += 1
                return self.function("anonymous")
            case "{":
                return self.table()
            case _:
                return self.suffixed()
    func expr(self, limit):
        let k = self.ks[self.p]
        let line = self.ls[self.p]
        let e = nil
        if k == "not" or k == "-" or k == "#":
            self.p += 1
            let x = self.expr(12)
            if k == "-" and x.k == "num" and not x.a.starts_with("-") and x.a != "0":
                e = N("num", line, f"-{x.a}")
            else:
                e = N("un", line, k, x)
        else:
            e = self.simple()
        while true:
            let op = self.ks[self.p]
            let pr = PREC[op]
            if pr == nil or pr[0] <= limit:
                return e
            line = self.ls[self.p]
            self.p += 1
            let r = self.expr(pr[1])
            if op == "*":
                as_float(e)
                as_float(r)
            e = N("bin", line, op, e, r)

func quoted(s):
    if L.find(s, "[%c\"\\]") == nil and not high(s):
        return f"\"{s}\""
    let out = ["\""]
    let n = L.size(s)
    let i = 0
    let plain = 0
    while i < n:
        let c = s[i]
        if c >= 128:
            let m = 2 if c >= 0xC2 and c < 0xE0 else 3 if c >= 0xE0 and c < 0xF0 else 4 if c >= 0xF0 and c < 0xF5 else 0
            let ok = m > 0 and i + m <= n
            for q in range(1, m if ok else 1):
                if s[i + q] & 0xC0 != 0x80:
                    ok = false
            if ok and ((c == 0xE0 and s[i + 1] < 0xA0) or (c == 0xED and s[i + 1] >= 0xA0) or (c == 0xF0 and s[i + 1] < 0x90) or (c == 0xF4 and s[i + 1] >= 0x90)):
                ok = false
            if not ok:   # bytes that are no text
                let h = [L.format("%02x", s[q]) for q in range(n)]
                return f"L.hex(\"{h.join('')}\")"
            i += m
            continue
        if c < 32 or c == 127 or c == 34 or c == 92:
            if i > plain:
                out.append(s.slice(plain, i))
            out.append("\\n" if c == 10 else "\\t" if c == 9 else "\\r" if c == 13 else "\\\"" if c == 34 else "\\\\" if c == 92 else L.format("\\x%02X", c))
            plain = i + 1
        i += 1
    if n > plain:
        out.append(s.slice(plain, n))
    out.append("\"")
    return out.join("")
func high(s):
    for i in range(L.size(s)):
        if s[i] >= 128:
            return true
    return false

func is_atom(s):   # code that may be written twice
    return L.find(s, "^[%w_]+$") != nil or L.find(s, "^\"[^\"\\]*\"$") != nil or L.find(s, "^%-%d+$") != nil

# the libraries and functions that are there from the start: reading them needs no look at the metatable of the globals
const KNOWN = {string: true, table: true, math: true, coroutine: true, os: true, io: true, debug: true, bit: true, jit: true, package: true, love: true, print: true, "type": true, tostring: true,
    tonumber: true, "assert": true, error: true, pcall: true, xpcall: true, select: true, pairs: true, ipairs: true, next: true, rawget: true, rawset: true, rawequal: true, setmetatable: true,
    getmetatable: true, unpack: true, load: true, loadstring: true, dofile: true, require: true, collectgarbage: true, _G: true}
class Gen:
    let name = ""
    let out = []
    let map = []
    let ind = 0
    let line = 1
    let tmps = 0
    let fs = nil
    let gset = {}
    let loops = []
    let own_env = false     # the globals are a table given by the caller: nothing is known about them
    let cells = false       # every function has its own variable for the table of its globals (setfenv, module): E<id>[0]
    let G = "G"             # the globals of the function being written
    let top = false     # statements of the main chunk run as module code
    func init(self, name, gset):
        self.name = name
        self.gset = gset
        self.out = []
        self.map = []
        self.loops = []
    func emit(self, s):
        self.out.append(f"{L.rep('    ', self.ind)}{s}")
        self.map.append(self.line)
    func tmp(self):
        self.tmps += 1
        return f"_t{self.tmps}"
    # "math.floor" for an expression that is that library function, nil otherwise
    func std(self, n):
        if self.own_env:
            return nil
        if n.k == "glob":
            return nil if self.gset[n.a] else n.a
        if n.k == "idx" and n.b.k == "str" and n.a.k == "glob":
            let q = f"{n.a.a}.{n.b.a}"
            return nil if self.gset[q] or self.gset[n.a.a] else q
        if n.k == "loc" and not n.a.set and n.a.val != nil:
            return self.std(n.a.val)
        return nil
    func is_int(self, n):
        if n.k == "num":
            return n.a.find(".") < 0 and n.a.find("e") < 0
        if n.k == "un":
            return n.a == "#" or (n.a == "-" and self.is_int(n.b))
        if n.k == "bin":
            return (n.a == "+" or n.a == "-" or n.a == "*") and self.is_int(n.b) and self.is_int(n.c)
        if n.k == "loc":
            return not n.a.set and (n.a.int or (n.a.val != nil and self.is_int(n.a.val)))
        if n.k == "call":
            let s = self.std(n.a)
            return s == "math.floor" or s == "math.ceil"
        return false
    # may the expression give several values?
    func several(self, n):
        if n.k == "va":
            return true
        if n.k == "meth":
            if n.a.k == "str":
                let s = STD[f"string.{n.b}"]
                return s == nil or s[3] > 0
            return true
        if n.k != "call":
            return false
        let s = self.std(n.a)
        if s == "select" and len(n.b) > 0 and n.b[0].k == "str" and n.b[0].a == "#":
            return false
        if s != nil:
            if STD[s] != nil:
                return STD[s][3] > 0
            if SINGLE[s]:
                return false
        if n.a.k == "loc" and not n.a.a.set and n.a.a.fun != nil:
            return n.a.a.fun.multi
        return true
    # one value
    func ex(self, n):
        match n.k:
            case "nil" | "true" | "false":
                return n.k
            case "num":
                return n.a if not n.a.starts_with("-") else f"({n.a})"
            case "str":
                return quoted(n.a)
            case "loc":
                let v = n.a
                return v.fun.name if v.fun != nil and not v.set else v.name
            case "glob":
                if not self.own_env and KNOWN[n.a] and not self.gset[n.a]:
                    return f"G[\"{n.a}\"]"
                return f"({self.G}[\"{n.a}\"] ?? L.miss({self.G}, \"{n.a}\"))"
            case "va":
                return f"L.one(va{n.a.id})"
            case "par":
                return self.ex(n.a)
            case "fn":
                return self.function(n.a)
            case "tab":
                return self.table(n)
            case "idx":
                let s = self.std(n)
                if s == "math.pi":
                    return "3.141592653589793"
                if s == "math.huge":
                    return "M.inf"
                return self.index(self.ex(n.a), self.ex(n.b))
            case "call" | "meth":
                if n.k == "call" and len(n.b) == 2 and n.b[1].k == "va" and self.several(n) and self.std(n.a) == "select":
                    return f"L.pick(va{n.b[1].a.id}, {self.ex(n.b[0])})"
                let c = self.call(n)
                return f"L.one({c})" if self.several(n) else c
            case "un":
                let x = self.ex(n.b)
                return f"(not {x})" if n.a == "not" else f"(-{x})" if n.a == "-" else f"L.size({x})"
            case _:
                return self.binary(n)
    func index(self, o, k):
        if not is_atom(o):
            let t = self.tmp()
            if is_atom(k):
                return f"(({t} := {o})[{k}] ?? L.miss({t}, {k}))"
            let u = self.tmp()
            return f"(({t} := {o})[({u} := {k})] ?? L.miss({t}, {u}))"
        if is_atom(k):
            return f"({o}[{k}] ?? L.miss({o}, {k}))"
        let u = self.tmp()
        return f"({o}[({u} := {k})] ?? L.miss({o}, {u}))"
    func plain_value(self, n):   # certainly no table: == needs no metamethod
        if n.k == "num" or n.k == "str" or n.k == "nil" or n.k == "true" or n.k == "false" or n.k == "fn" or (n.k == "un" and n.a != "-"):
            return true
        if n.k == "bin":
            return n.a in ["==", "~=", "<", ">", "<=", ">="] or self.is_int(n)      # arithmetic may be a metamethod that gives a table
        if n.k == "loc":
            return n.a.int
        if n.k == "call":
            let s = self.std(n.a)
            return s != nil and STD[s] != nil and STD[s][3] == 0 and s != "setmetatable" and s != "getmetatable" and s != "rawget" and s != "table.remove"
        return false
    func binary(self, n):
        let op = n.a
        if op == "..":
            let parts = [self.ex(n.b)]
            let r = n.c
            while r.k == "bin" and r.a == "..":
                parts.append(self.ex(r.b))
                r = r.c
            parts.append(self.ex(r))
            return f"L.cat({parts.join(', ')})"
        if op == "==" or op == "~=":
            let a = self.ex(n.b)
            let b = self.ex(n.c)
            if self.plain_value(n.b) or self.plain_value(n.c):
                return f"({a} {'==' if op == '==' else '!='} {b})"
            return f"L.eq({a}, {b})" if op == "==" else f"(not L.eq({a}, {b}))"
        if op == "<" or op == ">" or op == "<=" or op == ">=" or op == "^":
            return f"({self.ex(n.b)} {'**' if op == '^' else op} {self.ex(n.c)})"
        # a chain a + b - c ... without a pair of parentheses for each step
        let level = PREC[op][0]
        let spine = []
        let l = n
        while l.k == "bin" and PREC[l.a][0] == level:
            spine.append(l)
            l = l.b
        let parts = [self.ex(l)]
        spine.reverse()
        for q in spine:
            parts.append(q.a)
            parts.append(self.ex(q.c))
        return f"({parts.join(' ')})"
    func table(self, n):
        let pieces = []
        let cur = []
        let tail = nil
        let i = 1
        let last = len(n.a) - 1
        for j, it in n.a:
            if it[0] == nil:
                if j == last and self.several(it[1]):
                    tail = f"{i}, {self.multi(it[1])}"
                    break
                cur.append(f"{i}: {self.ex(it[1])}")
                i += 1
            else:
                let k = self.ex(it[0])
                cur.append(f"{k if it[0].k == 'str' and k.starts_with('\"') else f'({k})'}: {self.ex(it[1])}")
            if len(cur) == 60:
                pieces.append(f"{{{cur.join(', ')}}}")
                cur = []
        if len(cur) > 0 or len(pieces) == 0:
            pieces.append(f"{{{cur.join(', ')}}}")
        while len(pieces) > 1:   # long constructors in a shallow tree of joins
            let up = []
            for a in range(0, len(pieces), 60):
                let part = pieces[a:a + 60 if a + 60 < len(pieces) else len(pieces)]
                up.append(f"L.join({part.join(', ')})" if len(part) > 1 else part[0])
            pieces = up
        return pieces[0] if tail == nil else f"L.ext({pieces[0]}, {tail})"
    # all values: a plain value or an array of them
    func multi(self, n):
        if n.k == "va":
            return f"va{n.a.id}"
        if n.k == "call" or n.k == "meth":
            return self.call(n)
        return self.ex(n)
    # ...values: the call's values as an argument list
    func spill(self, n, as_list = false):   # as_list: for [a, b, ...values], where one value has to be a list too
        if n.k == "va":
            return f"...va{n.a.id}"
        let s = self.std(n.a) if n.k == "call" else nil
        return f"...{self.call(n)}" if s != nil and STD[s] != nil and STD[s][3] == 2 else f"...L.{'vals' if as_list else 'mv'}({self.call(n)})"
    # the argument list; `most` = how many the callee takes (-1: any), `least` pads with nil
    func arglist(self, args, most = -1, least = 0):
        let r = []
        let last = len(args) - 1
        for i, a in args:
            if i == last and self.several(a) and not (most >= 0 and i + 1 >= most):
                r.append(self.spill(a))
                return r
            if most >= 0 and i >= most and a.k != "call" and a.k != "meth":
                self.ex(a)
                continue
            r.append(self.ex(a))
        while len(r) < least:
            r.append("nil")
        return r
    func call(self, n):
        if n.k == "meth":
            if n.a.k == "str" and STD[f"string.{n.b}"] != nil:
                let s = STD[f"string.{n.b}"]
                return f"{s[0]}({[quoted(n.a.a), ...self.arglist(n.c, s[2] - 1 if s[2] >= 0 else -1)].join(', ')})"
            let o = self.ex(n.a)
            let pre = ""
            let t = o
            if not is_atom(o) or n.a.k == "str":
                t = self.tmp()
                o = f"({t} := {o})"
            let args = [t, ...self.arglist(n.c)]
            return f"({o}[\"{n.b}\"] ?? L.miss({t}, \"{n.b}\"))({args.join(', ')})"
        let s = self.std(n.a)
        let args = n.b
        if s == "select" and len(args) == 2 and args[1].k == "va":
            if args[0].k == "str" and args[0].a == "#":
                return f"len(va{args[1].a.id})"
            return f"L.select({self.ex(args[0])}, va{args[1].a.id})"
        if s == "math.pow" and len(args) == 2:
            return f"({self.ex(args[0])} ** {self.ex(args[1])})"
        if s == "math.log" and len(args) == 1:
            return f"G[\"math\"][\"log\"]({self.ex(args[0])})"
        if self.cells and n.a.k == "glob":
            let own = self.G[:len(self.G) - 3]
            if n.a.a == "setfenv" and len(args) == 2 and args[0].k == "num" and args[0].a == "1":
                return f"H[0]({own}, {self.ex(args[1])})"
            if n.a.a == "getfenv" and (len(args) == 0 or args[0].k == "num" and args[0].a == "1"):
                return self.G
            if n.a.a == "module":
                return f"H[1]({[own, ...self.arglist(args)].join(', ')})"
        # a program that asks whether there is an ffi does without; `require "ffi"` alone gives one that knows the system but no C (lovelua)
        if n.a.k == "glob" and n.a.a == "pcall" and len(args) == 2 and args[0].k == "glob" and args[0].a == "require" and args[1].k == "str" and args[1].a == "ffi":
            args[1].a = "ffi?"
        let d = STD[s] if s != nil else nil
        if d != nil and len(args) >= d[1] and (d[2] < 0 or len(args) <= d[2]):
            if (s == "math.max" or s == "math.min") and len(args) > 2:    # of two at a time: compiled code has that inline
                let al = self.arglist(args, -1)
                if not al[len(al) - 1].starts_with("..."):
                    let m = al[0]
                    for k in range(1, len(al)):
                        m = f"{d[0]}({m}, {al[k]})"
                    return m
            # table.insert(t, f()) takes one value of f: more would be a mistake, and the usual call need not build an argument array
            return f"{d[0]}({self.arglist(args, 2 if s == 'table.insert' and len(args) == 2 else d[2]).join(', ')})"
        if n.a.k == "loc" and not n.a.a.set and n.a.a.fun != nil:
            let f = n.a.a.fun
            let np = len(f.params)
            return f"{f.name}({self.arglist(args, -1 if f.vararg else np, np).join(', ')})"
        let f = self.ex(n.a)
        return f"{f}({self.arglist(args).join(', ')})"
    # emits the function before the statement being written; its name
    func function(self, f):
        let fs = self.fs
        let top = self.top
        let loops = self.loops
        let line = self.line
        self.fs = f
        self.top = false
        self.loops = []
        let ps = [v.name for v in f.params]
        if f.vararg:
            ps.append(f"...va{f.id}")
        let g = self.G
        if self.cells:
            self.emit(f"let E{f.id} = [{g}]")
            self.G = f"E{f.id}[0]"
        self.emit(f"func {f.name}({ps.join(', ')}):")
        self.body(f.body)
        if self.cells:
            self.G = g
            self.emit(f"H[2]({f.name}, E{f.id})")
        self.fs = fs
        self.top = top
        self.loops = loops
        self.line = line
        return f.name
    func body(self, stats, after = nil):
        self.ind += 1
        let n = len(self.out)
        self.block(stats)
        if after != nil:
            after()
        if len(self.out) == n:
            self.emit("pass")
        self.ind -= 1
    func block(self, stats):
        for i, s in stats:
            self.line = s.line
            self.statement(s, stats, i)
    func fail(self, line, msg):
        syntax_error(self.name, line, msg)
    # the header of a loop, with a label when the function has gotos
    func enter(self, head, body, stats, i, can_continue = true):
        let cont = {}
        let j = len(body) - 1
        while j >= 0 and body[j].k == "label":
            cont[body[j].a] = true
            j -= 1
        let brk = {}
        j = i + 1
        while j < len(stats) and stats[j].k == "label":
            brk[stats[j].a] = true
            j += 1
        self.tmps += 1
        let label = f"_l{self.tmps}"
        self.loops.append([label, cont, brk, can_continue])
        self.emit(f"{label}: {head}" if self.fs.jumps else head)
    func statement(self, s, stats, i):
        match s.k:
            case "local":
                self.local(s)
            case "lfunc":
                if s.a.set:
                    self.emit(f"let {s.a.name} = nil")
                    self.emit(f"{s.a.name} = {self.function(s.b.a)}")
                else:
                    self.function(s.b.a)
            case "set":
                self.assign(s)
            case "call":
                self.emit(self.call(s.a))
            case "do":
                self.block(s.a)
            case "ret":
                let v = self.values(s.a)
                if self.top:
                    self.emit(f"L.put({v})")
                else:
                    self.emit(f"return {v}")
            case "break":
                if len(self.loops) == 0:
                    self.fail(s.line, "no loop to break")
                self.emit("break")
            case "label":
                pass
            case "goto":
                self.jump(s)
            case "if":
                let conds = [self.ex(c) for c in s.a]
                for j, c in conds:
                    self.line = s.a[j].line
                    self.emit(f"{'if' if j == 0 else 'elif'} {c}:")
                    self.body(s.b[j])
                if s.c != nil and len(s.c) > 0:
                    self.emit("else:")
                    self.body(s.c)
            case "while":
                let mark = len(self.out)
                let c = self.ex(s.a)
                if len(self.out) == mark:
                    self.enter(f"while {c}:", s.b, stats, i)
                    self.body(s.b)
                else:   # the condition makes a function: it belongs into the loop
                    while len(self.out) > mark:
                        self.out.pop()
                        self.map.pop()
                    self.enter("while true:", s.b, stats, i)
                    self.ind += 1
                    self.emit(f"if not {self.ex(s.a)}:")
                    self.ind += 1
                    self.emit("break")
                    self.ind -= 2
                    self.body(s.b)
                self.loops.pop()
            case "repeat":
                self.enter("while true:", s.a, stats, i, false)
                let ends = len(s.a) > 0 and (s.a[len(s.a) - 1].k == "ret" or s.a[len(s.a) - 1].k == "break")
                self.body(s.a, nil if ends else func(): self.until(s.b))
                self.loops.pop()
            case "for":
                self.numeric(s, stats, i)
            case "in":
                self.generic(s, stats, i)
            case _:
                self.fail(s.line, f"cannot translate '{s.k}'")
    func until(self, c):
        self.line = c.line
        self.emit(f"if {self.ex(c)}:")
        self.emit("    break")
    func jump(self, s):
        let j = len(self.loops) - 1
        while j >= 0:
            let l = self.loops[j]
            if l[1][s.a]:
                if not l[3]:
                    self.fail(s.line, f"goto {s.a}: a jump to the end of a repeat loop is not supported")
                self.emit(f"continue {l[0]}")
                return nil
            if l[2][s.a]:
                self.emit(f"break {l[0]}")
                return nil
            j -= 1
        self.fail(s.line, f"goto {s.a}: only jumps to the end of a loop or right behind it are supported")
    # what a return statement hands over
    func values(self, es):
        if len(es) == 0:
            return "nil"
        if len(es) == 1:
            return self.multi(es[0])
        let r = []
        for i, e in es:
            if i == len(es) - 1 and self.several(e):
                r.append(self.spill(e, true))
            else:
                r.append(self.ex(e))
        return f"[{r.join(', ')}]"
    # the values of an expression list for n targets, as code strings
    func spread(self, es, n):
        let r = []
        for i, e in es:
            if i == len(es) - 1 and n > i + 1 and self.several(e):
                let t = self.tmp()
                self.emit(f"let {t} = {self.multi(e)}")
                for q in range(n - i):
                    r.append(f"L.nth({t}, {q})")
                return r
            if i >= n:
                if e.k == "call" or e.k == "meth":
                    self.emit(self.call(e))
            elif i == n - 1 and len(es) == n:
                r.append(self.ex(e))
            else:
                r.append(self.ex(e))
        while len(r) < n:
            r.append("nil")
        return r
    func local(self, s):
        let vs = s.a
        if len(vs) == 1 and len(s.b) == 1:
            let v = vs[0]
            if v.fun != nil and not v.set:
                self.function(v.fun)
                return nil
            self.emit(f"let {v.name} = {self.ex(s.b[0])}")
            return nil
        let r = self.spread(s.b, len(vs))
        for i, v in vs:
            if v.fun != nil and not v.set:
                continue
            self.emit(f"let {v.name} = {r[i]}")
    func target(self, t, fixed):
        if t.k == "loc":
            return t.a.name
        if t.k == "glob":
            return f"{self.G}[\"{t.a}\"]"
        let o = self.ex(t.a)
        let k = self.ex(t.b)
        if fixed:   # evaluated before any of the assignments
            if t.a.k != "loc" or t.a.a.set:
                let u = self.tmp()
                self.emit(f"let {u} = {o}")
                o = u
            if t.b.k != "str" and t.b.k != "num" and (t.b.k != "loc" or t.b.a.set):
                let u = self.tmp()
                self.emit(f"let {u} = {k}")
                k = u
        return f"{o}[{k}]"
    func assign(self, s):
        if len(s.a) == 1 and len(s.b) == 1:
            let v = self.ex(s.b[0])
            self.emit(f"{self.target(s.a[0], false)} = {v}")
            return nil
        let ts = [self.target(t, true) for t in s.a]
        let r = self.spread(s.b, len(ts))
        let vs = []
        for x in r:
            if x == "nil":
                vs.append(x)
                continue
            let u = self.tmp()
            self.emit(f"let {u} = {x}")
            vs.append(u)
        for i in range(len(ts) - 1, -1, -1):   # the last one first, as Lua does it: a, a = 1, 2 leaves 1
            self.emit(f"{ts[i]} = {vs[i]}")
    func numeric(self, s, stats, i):
        let v = s.a
        let step = 1
        if s.d != nil:
            step = to_int(s.d.a) if s.d.k == "num" and self.is_int(s.d) else 0
        let a = self.ex(s.b)
        let huge = s.c.k == "idx" and self.std(s.c) == "math.huge"
        let b = self.ex(s.c)
        if step != 0 and self.is_int(s.b) and not huge:
            v.int = not v.set
            if s.c.k == "num" and self.is_int(s.c):
                b = to_string(to_int(s.c.a) + (1 if step > 0 else -1))
            elif step > 0:
                b = f"{b} + 1" if self.is_int(s.c) else f"L.ifloor({b}) + 1"
            else:
                b = f"{b} - 1" if self.is_int(s.c) else f"L.iceil({b}) - 1"
            self.enter(f"for {v.name} in range({a}, {b}{'' if step == 1 else f', {step}'}):", s.e, stats, i)
            self.body(s.e)
            self.loops.pop()
            return nil
        let x = self.tmp()
        let e = self.tmp()
        self.emit(f"let {x} = {a} + 0")
        self.emit(f"let {e} = {b} + 0")
        let st = to_string(step)
        let head = f"while {x} <= {e}:" if step > 0 else f"while {x} >= {e}:"
        let q = 0.0
        if step == 0 and s.d.k == "num" and "x" not in s.d.a and "X" not in s.d.a:   # a step written as a number has a known sign
            q = to_float(s.d.a)
        if q > 0 or q < 0:
            st = self.ex(s.d)
            head = f"while {x} <= {e}:" if q > 0 else f"while {x} >= {e}:"
        elif step == 0:
            st = self.tmp()
            self.emit(f"let {st} = {self.ex(s.d)} + 0")
            head = f"while (({st} > 0 and {x} <= {e}) or ({st} <= 0 and {x} >= {e})):"
        self.enter(head, s.e, stats, i)
        self.ind += 1
        self.emit(f"let {v.name} = {x}")
        self.emit(f"{x} += {st}")
        self.ind -= 1
        self.body(s.e)
        self.loops.pop()
    func generic(self, s, stats, i):
        let vs = s.a
        let f = nil
        if len(s.b) == 1 and s.b[0].k == "call" and len(s.b[0].b) == 1 and not self.several(s.b[0].b[0]):
            let q = self.std(s.b[0].a)
            if q == "pairs" or q == "ipairs":
                f = f"L.{q}({self.ex(s.b[0].b[0])})"
        elif len(s.b) == 2 and self.std(s.b[0]) == "next" and not self.several(s.b[1]):
            f = f"L.pairs({self.ex(s.b[1])})"
        if f != nil:
            let second = vs[1].name if len(vs) > 1 else self.tmp()
            self.enter(f"for {vs[0].name}, {second} in {f}:", s.c, stats, i)
            self.ind += 1
            for q in range(2, len(vs)):
                self.emit(f"let {vs[q].name} = nil")
            self.ind -= 1
            self.body(s.c)
            self.loops.pop()
            return nil
        let r = self.spread(s.b, 3)
        let fn = self.tmp()
        let st = self.tmp()
        let c = self.tmp()
        self.emit(f"let {fn} = {r[0]}")
        self.emit(f"let {st} = {r[1]}")
        self.emit(f"let {c} = {r[2]}")
        # pairs or ipairs after all (`local it = first and pairs or ipairs`, or a function that gives what they give)?  Then a loop over the table
        let twice = self.may_pair(s.b[0]) and weight(s.c) < 80
        if twice:
            let it = self.tmp()
            self.emit(f"let {it} = L.known({fn}, {st}, {c})")
            self.emit(f"if {it} != nil:")
            self.ind += 1
            self.enter(f"for {vs[0].name}, {vs[1].name if len(vs) > 1 else self.tmp()} in {it}:", s.c, stats, i)
            self.ind += 1
            for q in range(2, len(vs)):
                self.emit(f"let {vs[q].name} = nil")
            self.ind -= 1
            self.body(s.c)
            self.loops.pop()
            self.ind -= 1
            self.emit("else:")
            self.ind += 1
        self.enter("while true:", s.c, stats, i)
        self.ind += 1
        let t = self.tmp()
        self.emit(f"let {t} = {fn}({st}, {c})")
        for q, v in vs:
            self.emit(f"let {v.name} = {f'L.nth({t}, {q})' if len(vs) > 1 else f'L.one({t})'}")
        self.emit(f"if {vs[0].name} == nil:")
        self.emit("    break")
        self.emit(f"{c} = {vs[0].name}")
        self.ind -= 1
        self.body(s.c)
        self.loops.pop()
        if twice:
            self.ind -= 1
    func may_pair(self, e):     # can the first value of a `for` be next, or a call give what pairs() gives?
        if e.k != "call":
            return e.k == "loc" and not e.a.num
        let f = e.a
        if f.k == "loc" and f.a.fun != nil:
            return f.a.fun.rets.any(r => len(r) > 0 and (r[0].k == "call" or r[0].k == "glob" or r[0].k == "loc" and r[0].a.fun == nil))
        return self.std(f) == nil

# how much code is it?  Loops that may be written twice count so
func weight(x):
    if type(x) == "array":
        let n = 0
        for e in x:
            n += weight(e)
        return n
    if x is Fun:
        return 1000
    if not (x is N):
        return 0
    if x.k == "label" or x.k == "goto":
        return 1000
    if x.k == "loc" or x.k == "num" or x.k == "str":
        return 1
    let n = 1 + weight(x.a) + weight(x.b) + weight(x.c) + weight(x.d) + weight(x.e)
    return n * 2 if x.k == "in" else n
# is the value of the expression true or false, whatever its parts are?
func truth(n):
    if n.k == "bin":
        return n.a in ["==", "~=", "<", ">", "<=", ">="] or ((n.a == "and" or n.a == "or") and truth(n.b) and truth(n.c))
    return n.k == "true" or n.k == "false" or n.k == "un" and n.a == "not" or n.k == "par" and truth(n.a)
# does the code use setfenv, getfenv or module?
func changes_env(ps):
    for i, v in ps.vs:
        if ps.ks[i] == "name" and (v == "setfenv" or v == "getfenv" or v == "module" and (ps.ks[i + 1] == "(" or ps.ks[i + 1] == "str")):
            return true
    return false
# env: 1 = the chunk's table of globals can be changed later: put() gets [function, setter]; 2 = it will be, so `print` or `math.floor` may be anything
export func translate(src, name, as_function = false, env = 0):
    let ps = Parser(src, name)
    let main = ps.chunk()
    ps.fl.solve()
    let g = Gen(name, ps.gset)
    let cells = changes_env(ps)
    g.own_env = env == 2 or cells
    # which functions can give several values: from "none" upwards until nothing changes
    let changed = true
    while changed:
        changed = false
        for f in ps.funs:
            if not f.multi:
                for es in f.rets:
                    if len(es) > 1 or (len(es) == 1 and g.several(es[0])):
                        f.multi = true
                        f.name = f"{f.name}_m"          # l_load (lib_lua.c) reads this off
                        changed = true
    for f in ps.funs:   # which ones always give true or false (an `__eq` that does is called like any function; read off by l_load)
        if not f.multi and f.id != main.id and len(f.body) > 0 and f.body[len(f.body) - 1].k == "ret" and f.rets.all(r => len(r) == 1 and truth(r[0])):
            f.name = f"{f.name}_b"
    let n = len(main.body)
    let ends = n > 0 and main.body[n - 1].k == "ret"
    g.line = 0
    g.emit("import _lua as L")
    g.emit("import math as M")
    g.emit("let G = L.globals()")
    if cells:
        main.name = "chunk"
        g.emit("let H = []")
        g.emit("func set_env(h, g):")
        g.emit("    H = h")
        g.emit("    G = g")
        g.emit("func make():")
        g.ind = 1
        g.cells = true
        g.function(main)
        g.emit("return chunk")
        g.ind = 0
        g.emit("L.put([make, set_env])")
        return [f"{g.out.join('\n')}\n", g.map, true, true]
    if as_function or len(main.rets) > (1 if ends else 0):
        main.name = "chunk"
        g.function(main)
        if env > 0:
            g.emit("func set_globals(t):")
            g.emit("    G = t")
        g.emit("L.put(chunk)" if env == 0 else "L.put([chunk, set_globals])")
        return [f"{g.out.join('\n')}\n", g.map, true, false]
    g.fs = main
    g.top = true
    g.emit("let va0 = []")
    g.block(main.body)
    return [f"{g.out.join('\n')}\n", g.map, false, false]
