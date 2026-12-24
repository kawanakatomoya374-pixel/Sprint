# lua: runs Lua 5.1 / LuaJIT code in a Sprint program.
#
#   import lua
#   lua.run("print('hello', _VERSION)", "hello.lua")
#   lua.run_file("main.lua")
#   lua.G["score"]                    # Lua's globals are the table lua.G; a Lua table is a Sprint table
#
# The source is translated to Sprint (luafront) and compiled like any other module, so it runs at Sprint's speed. Numbers are Sprint's int and
# float: an integer result beyond 64 bits becomes a float. Several return values reach Sprint as an array.
# Not supported: setfenv (except on a function that load or loadstring gave), string.dump, the ffi and C modules, goto other than to the end of a loop (continue) or right behind it, and a
# coroutine that yields inside a metamethod, a sort comparison or a gsub function. There is no bytecode and no debug.sethook.
import _lua as L
import _love
import coroutine
import datecal
import fs
import gc
import io
import luafront
import math as mth
import sys
import time

let strings = {}
export let G = L.enable(strings)
let modules = 0
let last_trace = ""
let envs = {}          # function of a loaded chunk -> [setter of its globals, its globals]
let box = nil
let pass_on = nil      # what a coroutine yields to stop everything around it as well
export func set_pass_on(v):
    pass_on = v
let rng = [_love.seed(0xCBBF7A44, 0x0139408D)]
# where source text comes from: path -> text or nil. A host (the love module) puts its own in place
let readers = [func(path): read_disk(path)]

func read_disk(path):
    return fs.read_file(path) if fs.is_file(path) else nil
export func set_reader(f):
    readers[0] = f

func fail(msg):
    throw error("LuaError", msg)

# compiles Lua source. As a function: nothing runs yet, the function is returned; otherwise the chunk runs now and its value is returned
func build(src, name, as_function, env = 0):
    let r = luafront.translate(src, name, as_function, env)
    modules += 1
    let v = L.load(r[0], f"lua_chunk_{modules}", name, r[1])
    if r[2] and not as_function:
        return v()
    return v

export func run(src, name = "chunk"):
    return build(src, name, false)
export func compile(src, name = "chunk"):
    return build(src, name, true)
export func run_file(path):
    let s = readers[0](path)
    if s == nil:
        fail(f"cannot open {path}")
    return build(s, path, false)
# the Lua value of a caught error, and a text for people
export func error_value(e):
    return L.errval(e)
export func error_text(e):
    let v = L.errval(e)
    let s = L.tostring(v) if type(v) != "table" else to_string(L.tostring(v))
    return f"{s}\n\nstack traceback:\n{e.trace}"

# the command line: sprint lua FILE [ARGS...]
export func main():
    let args = {}
    for i in range(len(sys.args)):
        args[i] = sys.args[i]
    G["arg"] = args
    try:
        run_file(sys.args[0])
    catch e:
        io.eprint(f"lua: {error_text(e)}")
        sys.exit(1)

# ---- basic functions --------------------------------------------------------
func b_print(...a):
    io.write(f"{[L.tostring(x) for x in a].join('\t')}\n")
func b_assert(...a):
    if len(a) == 0:
        fail("bad argument #1 to 'assert' (value expected)")
    if not a[0]:
        if len(a) > 1:
            L.fail(a[1], 0)
        L.fail("assertion failed!", 0)
    return a if len(a) > 1 else a[0]
func b_pcall(f, ...a):
    try:
        let r = f(...a)
        return [true, ...L.mv(r)]
    catch e:
        last_trace = e.trace
        return [false, L.errval(e)]
func b_xpcall(f, h, ...a):
    try:
        let r = f(...a)
        return [true, ...L.mv(r)]
    catch e:
        last_trace = e.trace
        return [false, ...L.mv(h(L.errval(e)))]
func b_select(n, ...a):
    return L.select(n, a)
func b_pairs(t):
    if L.type(t) != "table":
        fail(f"bad argument #1 to 'pairs' (table expected, got {L.type(t)})")
    return [L.next, t, nil]
func inext(t, i):
    let v = t[i + 1]
    return nil if v == nil else [i + 1, v]
func b_ipairs(t):
    if L.type(t) != "table":
        fail(f"bad argument #1 to 'ipairs' (table expected, got {L.type(t)})")
    return [inext, t, 0]
func b_load(f, name = nil, mode = nil, env = nil):
    let s = f
    if L.type(f) == "function":
        let parts = []
        while true:
            let p = L.one(f())
            if p == nil or p == "":
                break
            parts.append(p)
        s = parts.join("")
    let n = name ?? s
    if n.starts_with("@") or n.starts_with("="):
        n = n.slice(1, len(n))
    else:
        n = f"[string \"{L.sub(L.gsub(n, '\n.*', '...')[0], 1, 40)}\"]"
    try:
        let r = build(s, n, true, 1 if env == nil else 2)
        envs[r[0]] = [r[1], G]
        return r[0] if env == nil else b_setfenv(r[0], env)
    catch e:
        return [nil, L.errval(e)]
func b_loadfile(path):
    let s = readers[0](path)
    if s == nil:
        return [nil, f"cannot open {path}"]
    return b_load(s, f"@{path}")
func b_dofile(path):
    return run_file(path)
func b_require(name):
    return require_in(G, name)
func require_in(E, name):
    let loaded = E["package"]["loaded"]
    let v = loaded[name]
    if v != nil:
        return v
    let pre = E["package"]["preload"][name]
    let r = nil
    if pre != nil:
        r = L.one(pre(name))
    else:
        let p = name.replace(".", "/")
        let found = nil
        let tried = []
        for q in E["package"]["path"].split(";"):
            let path = q.replace("?", p)
            let s = readers[0](path)
            if s != nil:
                found = [path, s]
                break
            tried.append(f"\n\tno file '{path}'")
        if found == nil:
            fail(f"module '{name}' not found:\n\tno field package.preload['{name}']{tried.join('')}")
        r = L.one(build(found[1], found[0], false) if E == G else load_in(E, found[1], found[0])(name))
    if r != nil:
        loaded[name] = r
    elif loaded[name] == nil:
        loaded[name] = true
    return loaded[name]
# a function of the source whose globals are those of the state E
export func load_in(E, src, name):
    let r = build(src, name, true, 2)
    envs[r[0]] = [r[1], G]
    return b_setfenv(r[0], E)
# the globals of another Lua state: the library as it was at the start, a package.loaded of its own, nothing of what the program has defined.
# hook(name) is asked first by its require
let fresh = {}
export func new_state(hook = nil):
    let E = {}
    for k, v in fresh:
        E[k] = v
        if type(v) == "table":
            E[k] = {}
            for i, x in v:
                E[k][i] = x
    E["_G"] = E
    let loaded = {"_G": E}
    for k in ["string", "table", "math", "coroutine", "os", "io", "debug", "bit", "jit"]:
        loaded[k] = E[k]
    loaded["table.new"] = t_new
    loaded["table.clear"] = t_clear
    E["package"] = {"loaded": loaded, "preload": {}, "path": G["package"]["path"], "cpath": "", "config": "/\n;\n?\n!\n-\n"}
    loaded["package"] = E["package"]
    E["require"] = func(name): own_require(E, name, hook)
    E["load"] = func(f, name = nil, mode = nil, env = nil): b_load(f, name, mode, env ?? E)
    E["loadstring"] = E["load"]
    E["loadfile"] = func(path): file_in(E, path)
    E["dofile"] = func(path): run_in(E, path)
    E["getfenv"] = func(f = nil): envs[f][1] if L.type(f) == "function" and envs[f] != nil else E
    return E
func own_require(E, name, hook):
    let v = hook(E, name) if hook != nil else nil
    return v if v != nil else require_in(E, name)
func file_in(E, path):
    let s = readers[0](path)
    return b_load(s, f"@{path}", nil, E) if s != nil else [nil, f"cannot open {path}"]
func run_in(E, path):
    let s = readers[0](path)
    if s == nil:
        fail(f"cannot open {path}")
    return load_in(E, s, path)()
func b_collect(what = "collect", arg = nil):
    if what == "count":
        return gc.stats()["heap_bytes"] / 1024.0
    if what == "collect" or what == nil:
        gc.collect()
    return 0
func b_setfenv(f, env):
    let e = envs[f] if L.type(f) == "function" else nil
    if e == nil:
        fail("setfenv works only on a function that load or loadstring gave")
    e[0](env)
    e[1] = env
    return f
func b_getfenv(f = nil):
    return envs[f][1] if L.type(f) == "function" and envs[f] != nil else G

# ---- math, table, string ----------------------------------------------------
func m_max(a, ...r):
    for x in r:
        if x > a:
            a = x
    return a
func m_min(a, ...r):
    for x in r:
        if x < a:
            a = x
    return a
func m_random(a = nil, b = nil):
    let r = _love.rand(rng)
    if a == nil:
        return r
    let lo = 1 if b == nil else L.iceil(a)
    let hi = L.ifloor(a if b == nil else b)
    if lo > hi:
        fail(f"bad argument #{1 if b == nil else 2} to 'random' (interval is empty)")
    return lo + L.ifloor(r * (hi - lo + 1))
func m_randomseed(x = 0):
    let v = L.ifloor((x ?? 0) + 0)
    v = v if type(v) == "int" else 0
    rng[0] = _love.seed(v & 0xffffffff, v >> 32 & 0xffffffff)
func m_modf(x):
    let i = L.ifloor(x) if x >= 0 else L.iceil(x)
    return [i, 0.0 if mth.is_inf(x) else x - i]
func m_log(x, base = nil):
    if base == nil:
        return mth.log(x)
    if base == 10:
        return m_log10(x)
    return mth.log(x) / mth.log(base)
func m_log10(x):
    let r = mth.log(x) / 2.302585092994046
    let n = mth.round(r) if r > -300 and r < 300 else 0
    return n + 0.0 if n >= 0 and 10.0 ** n == x else r
func m_frexp(x):
    if x == 0 or mth.is_inf(x) or mth.is_nan(x):
        return [x, 0]
    let e = 0
    let m = x + 0.0
    while mth.abs(m) >= 1:
        m /= 2.0
        e += 1
    while mth.abs(m) < 0.5:
        m *= 2.0
        e -= 1
    return [m, e]
func t_maxn(t):
    let n = 0
    for k, v in L.pairs(t):
        if L.type(k) == "number" and k > n:
            n = k
    return n
func t_pack(...a):
    let t = L.ext({}, 1, a)
    t["n"] = len(a)
    return t
func t_foreach(t, f):
    for k, v in L.pairs(t):
        let r = L.one(f(k, v))
        if r != nil:
            return r
func t_foreachi(t, f):
    for k, v in L.ipairs(t):
        let r = L.one(f(k, v))
        if r != nil:
            return r
func t_move(a, f, e, t, b = nil):
    let d = b ?? a
    if t > f:
        for i in range(e - f, -1, -1):
            d[t + i] = a[f + i]
    else:
        for i in range(0, e - f + 1):
            d[t + i] = a[f + i]
    return d
func t_new(a = 0, h = 0):
    return {}
func t_clear(t):
    for k, v in L.pairs(t):
        t[k] = nil
func s_gmatch(s, p):
    let state = [L.tostring(s), p, 0]
    return func(): L.gnext(state)

# ---- coroutines -------------------------------------------------------------
# yield cannot take a value back: what resume passes travels in `box`
func co_body(f):
    let a = box
    box = nil
    return f(...a)
func co_create(f):
    if L.type(f) != "function":
        fail(f"bad argument #1 to 'create' (function expected, got {L.type(f)})")
    return coroutine.create(func(): co_body(f))
func co_step(co, a):
    if L.type(co) != "thread":
        fail(f"bad argument #1 to 'resume' (coroutine expected)")
    let s = coroutine.status(co)
    if s != "suspended":
        fail(f"cannot resume {'dead' if s == 'dead' else 'non-suspended'} coroutine")
    box = a
    let r = coroutine.resume(co)
    while pass_on != nil and r == pass_on:           # a thread of the love module that waits inside a coroutine of its own: everything around it waits too
        yield r
        r = coroutine.resume(co)
    return r
func co_resume(co, ...a):
    try:
        let r = co_step(co, a)
        return [true, ...L.mv(r)]
    catch e:
        last_trace = e.trace
        return [false, L.errval(e)]
func co_yield(...a):
    if coroutine.current() == nil:
        fail("attempt to yield from outside a coroutine")
    yield a
    let r = box
    box = nil
    return r
func co_wrap(f):
    let co = co_create(f)
    return func(...a): co_step(co, a)
func co_status(co):
    return coroutine.status(co)
func co_running():
    return coroutine.current()

# ---- os, io, debug ----------------------------------------------------------
func o_time(t = nil):
    if t == nil:
        return L.ifloor(time.now())
    let d = datecal.to_days([L.ifloor(t["year"]), 1, 1])
    let m = L.ifloor(t["month"]) - 1
    d = datecal.to_days([L.ifloor(t["year"]) + m // 12, m % 12 + 1, 1]) + L.ifloor(t["day"]) - 1
    return d * 86400 + L.ifloor(t["hour"] ?? 12) * 3600 + L.ifloor(t["min"] ?? 0) * 60 + L.ifloor(t["sec"] ?? 0)
const DAYS = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"]
const MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"]
func o_date(f = nil, t = nil):   # the clock has no time zone: local time is UTC
    let fmt = f ?? "%c"
    let s = L.ifloor(t ?? time.now())
    if fmt.starts_with("!"):
        fmt = fmt.slice(1, len(fmt))
    let days = s // 86400
    let r = s % 86400
    let d = datecal.from_days(days)
    let wd = (days + 4) % 7
    let yd = days - datecal.to_days([d[0], 1, 1])
    let h = r // 3600
    let mi = r // 60 % 60
    if fmt.starts_with("*t"):
        return {"year": d[0], "month": d[1], "day": d[2], "hour": h, "min": mi, "sec": r % 60, "wday": wd + 1, "yday": yd + 1, "isdst": false}
    func two(x):
        return L.format("%02d", x)
    func part(c):
        match c:
            case "Y":
                return to_string(d[0])
            case "y":
                return two(d[0] % 100)
            case "m":
                return two(d[1])
            case "d":
                return two(d[2])
            case "H":
                return two(h)
            case "I":
                return two((h + 11) % 12 + 1)
            case "M":
                return two(mi)
            case "S":
                return two(r % 60)
            case "p":
                return "AM" if h < 12 else "PM"
            case "A":
                return DAYS[wd]
            case "a":
                return DAYS[wd].slice(0, 3)
            case "B":
                return MONTHS[d[1] - 1]
            case "b":
                return MONTHS[d[1] - 1].slice(0, 3)
            case "j":
                return L.format("%03d", yd + 1)
            case "x" | "D":
                return f"{two(d[1])}/{two(d[2])}/{two(d[0] % 100)}"
            case "X" | "T":
                return f"{two(h)}:{two(mi)}:{two(r % 60)}"
            case "F":
                return f"{d[0]}-{two(d[1])}-{two(d[2])}"
            case "c":
                return f"{DAYS[wd].slice(0, 3)} {MONTHS[d[1] - 1].slice(0, 3)} {L.format('%2d', d[2])} {two(h)}:{two(mi)}:{two(r % 60)} {d[0]}"
            case "%":
                return "%"
            case _:
                return f"%{c}"
    return L.gsub(fmt, "%%(.)", part)[0]
let started = time.monotonic()
func o_clock():
    return time.monotonic() - started
func o_exit(code = 0):
    sys.exit(0 if code == nil or code == true else 1 if code == false else code)
func o_remove(p):
    try:
        fs.remove(p)
        return true
    catch e:
        return [nil, f"{p}: {e.message}"]
func o_getenv(n):
    return nil

class LuaFile:
    let path = ""
    let data = ""
    let pos = 0
    let out = nil
    func init(self, path, data, out = nil):
        self.path = path
        self.data = data
        self.out = out
    func one(self, f):
        let n = L.size(self.data)
        let w = f if type(f) != "string" else f.replace("*", "")
        if type(w) == "string":
            if w.starts_with("a"):
                let s = L.sub(self.data, self.pos + 1)
                self.pos = n
                return s
            if self.pos >= n:
                return nil
            if w.starts_with("n"):
                let m = L.find(self.data, "^%s*[-+]?[%w.]+", self.pos + 1)
                if m == nil:
                    return nil
                self.pos = m[1]
                return L.tonumber(L.sub(self.data, m[0], m[1]))
            let e = L.find(self.data, "\n", self.pos + 1, true)
            let stop = n + 1 if e == nil else e[0]
            let s = L.sub(self.data, self.pos + 1, stop if w.starts_with("L") else stop - 1)
            self.pos = stop if stop < n else n
            return s
        if self.pos >= n and w > 0:
            return nil
        let s = L.sub(self.data, self.pos + 1, self.pos + w)
        self.pos += L.size(s)
        return s
    func read(self, ...fs):
        if len(fs) == 0:
            return self.one("l")
        return [self.one(f) for f in fs]
    func lines(self, f = "l"):
        return func(): self.one(f)
    func write(self, ...a):
        for x in a:
            if self.out == nil:
                io.write(L.tostring(x))
            else:
                self.out.append(L.tostring(x))
        return self
    func seek(self, whence = "cur", off = 0):
        let base = 0 if whence == "set" else self.pos if whence == "cur" or whence == nil else L.size(self.data)
        self.pos = mth.max(0, base + (off ?? 0))
        return self.pos
    func flush(self):
        if self.out != nil:
            fs.write_file(self.path, self.out.join(""))
        else:
            io.flush()
        return true
    func close(self):
        self.flush()
        return true
    func setvbuf(self, ...a):
        return true
let stdout = LuaFile("stdout", "")
func i_write(...a):
    for x in a:
        if L.type(x) != "string" and L.type(x) != "number":
            fail(f"bad argument #1 to 'write' (string expected, got {L.type(x)})")
        io.write(L.tostring(x))
    return stdout
func i_read(f = "l"):
    if type(f) == "string" and f.replace("*", "").starts_with("a"):
        return io.read_all()
    let s = io.read_line()
    if s == nil:
        return nil
    return L.tonumber(s) if type(f) == "string" and f.replace("*", "").starts_with("n") else s
func i_open(path, mode = "r"):
    let m = mode ?? "r"
    try:
        if m.starts_with("w"):
            fs.write_file(path, "")
            return LuaFile(path, "", [])
        let s = readers[0](path)
        if m.starts_with("a"):
            return LuaFile(path, "", [s ?? ""])
        if s == nil:
            return [nil, f"{path}: No such file or directory", 2]
        return LuaFile(path, s)
    catch e:
        return [nil, f"{path}: {e.message}", 13]
func i_lines(path):
    let s = readers[0](path)
    if s == nil:
        fail(f"{path}: No such file or directory")
    return LuaFile(path, s).lines()

func d_traceback(msg = nil, level = nil):
    return f"{'' if msg == nil else L.tostring(msg)}\nstack traceback:\n{last_trace}"
func d_getinfo(f = 1, what = nil):
    if L.type(f) == "function":
        return {"what": "Lua", "source": "?", "short_src": "?", "currentline": -1, "func": f}
    let w = L.where(f + 1)
    if w == nil:
        return nil
    return {"what": "Lua", "source": f"@{w[0]}", "short_src": w[0], "currentline": w[1], "linedefined": -1, "namewhat": ""}


func setup():
    for k, v in {"sub": L.sub, "byte": L.byte, "char": L.char, "upper": L.upper, "lower": L.lower, "reverse": L.reverse, "rep": L.rep, "len": L.size,
        "find": L.find, "match": L.match, "gmatch": s_gmatch, "gsub": L.gsub, "format": L.format}:
        strings[k] = v
    let g = {"_VERSION": "Lua 5.1", "print": b_print, "type": L.type, "tostring": L.tostring, "tonumber": L.tonumber, "assert": b_assert, "error": L.fail,
        "pcall": b_pcall, "xpcall": b_xpcall, "select": b_select, "pairs": b_pairs, "ipairs": b_ipairs, "next": L.next, "rawget": L.rawget,
        "rawset": L.rawset, "rawequal": L.rawequal, "rawlen": L.size, "setmetatable": L.setmetatable, "getmetatable": L.getmetatable, "unpack": L.unpack,
        "load": b_load, "loadstring": b_load, "loadfile": b_loadfile, "dofile": b_dofile, "require": b_require, "collectgarbage": b_collect,
        "setfenv": b_setfenv, "getfenv": b_getfenv, "string": strings}
    for k, v in g:
        G[k] = v
    G["_G"] = G
    G["table"] = {"insert": L.insert, "remove": L.remove, "concat": L.concat, "sort": L.sort, "unpack": L.unpack, "maxn": t_maxn, "getn": L.size, "pack": t_pack,
        "foreach": t_foreach, "foreachi": t_foreachi, "move": t_move}
    G["math"] = {"floor": L.ifloor, "ceil": L.iceil, "abs": mth.abs, "sqrt": mth.sqrt, "sin": mth.sin, "cos": mth.cos, "tan": mth.tan, "asin": mth.asin,
        "acos": mth.acos, "atan": mth.atan, "atan2": mth.atan2, "exp": mth.exp, "log": m_log, "log10": m_log10, "max": m_max, "min": m_min, "fmod": L.fmod,
        "mod": L.fmod, "modf": m_modf, "frexp": m_frexp, "ldexp": func(m, e): m * 2.0 ** e, "pow": func(a, b): a ** b, "pi": mth.pi, "huge": mth.inf,
        "random": m_random, "randomseed": m_randomseed, "deg": func(x): x * 57.29577951308232, "rad": func(x): x * 0.017453292519943295,
        "sinh": func(x): (mth.exp(x) - mth.exp(-x)) / 2.0, "cosh": func(x): (mth.exp(x) + mth.exp(-x)) / 2.0,
        "tanh": func(x): 1.0 if x > 20 else -1.0 if x < -20 else (mth.exp(x) - mth.exp(-x)) / (mth.exp(x) + mth.exp(-x))}
    let bit = {"band": L.band, "bor": L.bor, "bxor": L.bxor, "bnot": L.bnot, "lshift": L.lshift, "rshift": L.rshift, "arshift": L.arshift, "rol": L.rol,
        "ror": L.ror, "tobit": L.tobit, "tohex": L.tohex, "bswap": L.bswap}
    G["bit"] = bit
    G["coroutine"] = {"create": co_create, "resume": co_resume, "yield": co_yield, "wrap": co_wrap, "status": co_status, "running": co_running,
        "isyieldable": func(): coroutine.current() != nil}
    G["os"] = {"time": o_time, "clock": o_clock, "date": o_date, "exit": o_exit, "getenv": o_getenv, "remove": o_remove, "difftime": func(a, b): a - b}
    G["io"] = {"write": i_write, "read": i_read, "open": i_open, "lines": i_lines, "stdout": stdout, "stderr": stdout}
    G["debug"] = {"traceback": d_traceback, "getinfo": d_getinfo, "getlocal": func(...a): nil, "sethook": func(...a): nil, "gethook": func(...a): nil,
        "getmetatable": L.getmetatable, "setmetatable": L.setmetatable}
    let jit = {"version": "LuaJIT 2.1 (Sprint)", "version_num": 20100, "os": "Linux", "arch": "x64", "status": func(): true, "on": func(...a): nil,
        "off": func(...a): nil, "flush": func(...a): nil, "opt": {"start": func(...a): nil}}
    G["jit"] = jit
    let loaded = {"_G": G, "bit": bit, "jit": jit, "table.new": t_new, "table.clear": t_clear}
    for k in ["string", "table", "math", "coroutine", "os", "io", "debug"]:
        loaded[k] = G[k]
    G["package"] = {"loaded": loaded, "preload": {}, "path": "?.lua;?/init.lua", "cpath": "", "config": "/\n;\n?\n!\n-\n"}
    loaded["package"] = G["package"]
    for k, v in G:
        if k != "_G" and k != "package":
            fresh[k] = v
setup()
