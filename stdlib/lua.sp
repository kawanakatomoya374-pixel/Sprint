# lua: runs Lua 5.1 / LuaJIT code in a Sprint program.
#
#   import lua
#   lua.run("print('hello', _VERSION)", "hello.lua")
#   lua.run_file("main.lua")
#   lua.G["score"]                    # Lua's globals are the table lua.G; a Lua table is a Sprint table
#
# The source is translated to Sprint (luafront) and compiled like any other module, so it runs at Sprint's speed. Numbers are Sprint's int and
# float: an integer result beyond 64 bits becomes a float. Several return values reach Sprint as an array.
# Not supported: setfenv and getfenv with a level of 2 or more, string.dump, the ffi and C modules, goto other than to the end of a loop (continue) or right behind it, and a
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
let U8_PATTERN = L.char(91, 0, 45, 0x7f, 0xc2, 45, 0xf4, 93, 91, 0x80, 45, 0xbf, 93, 42)
let last_trace = nil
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
# (with env 1 or 2: [the function, a function that changes its globals])
func build(src, name, as_function, env = 0):
    let r = luafront.translate(src, name, as_function, env)
    modules += 1
    let v = L.load(r[0], f"lua_chunk_{modules}", name, r[1])
    if r[3]:
        v[1]([set_cell, new_module, note_env], G)
        v = v[0]()
        return [v, nil] if env > 0 else v if as_function else v()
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
# an error with just this text
export func raise(msg):
    L.fail(msg, 0)
# while an error is handled debug.traceback() tells where it happened, otherwise where the program is; nil: handled
export func set_trace(e):
    last_trace = e.trace if e != nil else nil
# a trace of Sprint, whose last line is the innermost call, as Lua writes one; the parts of the library that runs the code are left out
func lua_trace(text):
    let out = []
    for l in text.split("\n"):
        let m = L.match(l, "^%s*(.-):(%d+):%d+ in (.*)$")
        if type(m) != "array" or m[0].starts_with("<std>") or m[0].starts_with("<lua>") or m[0].starts_with("<love>") or m[0].starts_with("[love "):
            continue
        let name = L.match(m[2], "^(.-)_%d+$") ?? m[2]
        out.append(f"\n\t{m[0]}:{m[1]}: in " .. ("main chunk" if name == "<module>" or name == "chunk" else f"function '{name}'"))
    out.reverse()
    return out.join("")
export func type_name(v):
    return "no value" if v == nil else L.type(v)
export func error_text(e):
    let v = L.errval(e)
    let s = L.tostring(v) if type(v) != "table" else to_string(L.tostring(v))
    return f"{s}\nstack traceback:{lua_trace(e.trace)}"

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
        return [false, L.errval(e)]
func b_xpcall(f, h, ...a):
    try:
        let r = f(...a)
        return [true, ...L.mv(r)]
    catch e:
        last_trace = e.trace
        defer set_trace(nil)
        return [false, L.one(h(L.errval(e)))]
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
    let s = to_string(f) if type(f) in ["int", "float"] else f
    if L.type(f) == "function":
        let parts = []
        while true:
            let p = L.one(f())
            if p == nil or p == "":
                break
            parts.append(p)
        s = parts.join("")
    elif type(s) != "string":
        fail(f"bad argument #1 to 'load' (function expected, got {type_name(f)})")
    let n = name ?? s
    if n.starts_with("@") or n.starts_with("="):
        n = n.slice(1, len(n))
    else:
        n = f"[string \"{L.sub(L.gsub(n, '\n.*', '...')[0], 1, 40)}\"]"
    try:
        let r = build(s, n, true, 1 if env == nil else 2)
        if r[1] != nil:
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
    let tried = []
    for k, f in L.pairs(E["package"]["loaders"]):
        let v = f(name)
        let f1 = L.one(v)
        if L.type(f1) == "function":
            let extra = L.nth(v, 1)
            let r = L.one(f1(name, extra) if extra != nil else f1(name))
            if r != nil:
                loaded[name] = r
            elif loaded[name] == nil:
                loaded[name] = true
            return loaded[name]
        if type(f1) == "string":
            tried.append(f1)
    fail(f"module '{name}' not found:{tried.join('')}")
func from_preload(E):
    return func(name): E["package"]["preload"][name] ?? f"\n\tno field package.preload['{name}']"
func search(path, name, sep = ".", rep = "/"):
    let p = to_string(name) if sep == "" else to_string(name).replace(sep, rep)
    let tried = []
    for q in path.split(";"):
        let at = q.replace("?", p)
        if readers[0](at) != nil:
            return at
        tried.append(f"\n\tno file '{at}'")
    return [nil, tried.join("")]
func from_files(E):
    func loader(name):
        let r = search(E["package"]["path"], name)
        if type(r) == "array":
            return r[1]
        let s = readers[0](r)
        return compile(s, r) if E == G else load_in(E, s, r)
    return loader
# what `package` holds beside `loaded`
func package_of(E, loaded, path):
    let P = {"loaded": loaded, "preload": {}, "path": path, "cpath": "", "config": "/\n;\n?\n!\n-\n", "seeall": see_all, "searchpath": search,
        "loadlib": func(...a): [nil, "dynamic libraries not enabled; check your Lua installation", "absent"]}
    P["loaders"] = {1: from_preload(E), 2: from_files(E)}
    P["preload"]["table.new"] = func(...a): t_new
    P["preload"]["table.clear"] = func(...a): t_clear
    P["preload"]["utf8"] = func(...a): {"char": L.u8char, "charpattern": U8_PATTERN, "codepoint": L.u8codepoint, "codes": u_codes, "len": L.u8len, "offset": L.u8offset}
    loaded["package"] = P
    E["package"] = P
func u_codes(s = nil):
    if type(s) not in ["string", "int", "float"]:
        fail(f"bad argument #1 to 'codes' (string expected, got {type_name(s)})")
    return [L.u8next, s, 0]
# a function of the source whose globals are those of the state E
export func load_in(E, src, name):
    let r = build(src, name, true, 2)
    if r[1] != nil:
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
    package_of(E, loaded, G["package"]["path"])
    E["require"] = func(name): own_require(E, name, hook)
    E["load"] = func(f, name = nil, mode = nil, env = nil): b_load(f, name, mode, env ?? E)
    E["loadstring"] = E["load"]
    E["loadfile"] = func(path): file_in(E, path)
    E["dofile"] = func(path): run_in(E, path)
    E["getfenv"] = func(f = nil): envs[f][^1] if L.type(f) == "function" and envs[f] != nil else E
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
    if f == 0:
        fail("setfenv(0, ...) is not supported")
    if e == nil:
        fail("setfenv works only on functions of code that uses setfenv, or that load or loadstring gave")
    if len(e) == 1:
        set_cell(e, env)
        return f
    e[0](env)
    e[1] = env
    return f
func b_getfenv(f = nil):
    let e = envs[f] if L.type(f) == "function" else nil
    return e[^1] if e != nil else G

# Code that uses setfenv, getfenv or module keeps the globals of every function in a cell of its own, [table]
func set_cell(cell, env):
    if L.type(env) != "table":
        fail(f"bad argument #2 to 'setfenv' (table expected, got {type_name(env)})")
    cell[0] = env
func last_dot(s):
    let i = len(s) - 1
    while i >= 0 and s[i] != 46:
        i -= 1
    return i
func note_env(f, cell):
    envs[f] = cell
# module(name, ...): the running chunk's globals become the table of that module
func new_module(cell, name, ...how):
    let loaded = G["package"]["loaded"]
    let m = loaded[name]
    if L.type(m) != "table":
        let t = G
        let parts = to_string(name).split(".")
        for i, p in parts:
            if L.type(t[p]) != "table":
                if t[p] != nil:
                    fail(f"name conflict for module '{name}'")
                t[p] = {}
            t = t[p]
        m = t
        loaded[name] = m
    if m["_NAME"] == nil:
        m["_M"] = m
        m["_NAME"] = name
        let i = last_dot(name)
        m["_PACKAGE"] = name.slice(0, i + 1) if i >= 0 else ""
    cell[0] = m
    for f in how:
        f(m)
# a table takes the place of Lua's empty userdata: it can have a metatable, which is what it is for
func new_proxy(how = nil):
    let p = {}
    if how == true:
        L.setmetatable(p, {})
    elif how != nil and how != false:
        L.setmetatable(p, L.getmetatable(how))
    return p
func see_all(m):
    L.setmetatable(m, {"__index": G}) if L.getmetatable(m) == nil else L.rawset(L.getmetatable(m), "__index", G)

# ---- math, table, string ----------------------------------------------------


func m_random(a = nil, b = nil):
    let r = _love.rand(rng)
    if a == nil:
        return r
    let lo = 1 if b == nil else L.iceil(a)
    let hi = L.ifloor(a if b == nil else b)
    return lo + L.ifloor(r * (hi - lo + 1))
func m_randomseed(x = 0):
    let v = L.ifloor((x ?? 0) + 0)
    v = v if type(v) == "int" else 0
    rng[0] = _love.seed(v & 0xffffffff, v >> 32 & 0xffffffff)




func t_getn(t):
    if L.type(t) != "table":
        fail(f"bad argument #1 to 'getn' (table expected, got {type_name(t)})")
    return L.size(t)
func t_maxn(t):
    let n = 0
    for k, v in L.pairs(t):
        if L.type(k) == "number" and k > n:
            n = k
    return n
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
func s_gmatch(s = nil, p = nil):
    for i, v in [s, p]:
        if type(v) not in ["string", "int", "float"]:
            fail(f"bad argument #{i + 1} to 'gmatch' (string expected, got {type_name(v)})")
    let state = [L.tostring(s), L.tostring(p), 0]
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
        L.fail(f"cannot resume {'dead' if s == 'dead' else 'running' if s == 'running' else 'non-suspended'} coroutine", 0)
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
        return [false, L.errval(e)]
func co_yield(...a):
    if coroutine.current() == nil:
        L.fail("attempt to yield across C-call boundary", 0)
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
    for k in ["day", "month", "year"]:
        if t[k] == nil:
            fail(f"field '{k}' missing in date table")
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
            case "w":
                return to_string(wd)
            case "U":
                return two((yd + 7 - wd) // 7)
            case "W":
                return two((yd + 7 - (wd + 6) % 7) // 7)
            case "e":
                return L.format("%2d", d[2])
            case "D":
                return f"{two(d[1])}/{two(d[2])}/{two(d[0] % 100)}"
            case "F":
                return f"{d[0]}-{two(d[1])}-{two(d[2])}"
            case "T":
                return f"{two(h)}:{two(mi)}:{two(r % 60)}"
            case "R":
                return f"{two(h)}:{two(mi)}"
            case "h":
                return MONTHS[d[1] - 1].slice(0, 3)
            case "Z":
                return "UTC"
            case "z":
                return "+0000"
            case "s":
                return to_string(s)
            case "n":
                return "\n"
            case "t":
                return "\t"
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
let tmps = 0
func o_tmpname():
    tmps += 1
    return f"/tmp/lua_{tmps}"
func o_rename(a, b):
    try:
        fs.write_bytes(b, fs.read_bytes(a))
        fs.remove(a)
        return true
    catch e:
        return [nil, f"{a}: {e.message}", 13]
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
    if msg != nil and type(msg) not in ["string", "int", "float"]:
        return msg
    let t = last_trace
    if t == nil:
        try:
            fail("")
        catch e:
            t = e.trace
    return f"{'' if msg == nil else L.tostring(msg) .. '\n'}stack traceback:{lua_trace(t)}"
func d_getinfo(f = 1, what = nil):
    if L.type(f) == "function":
        return {"what": "Lua", "source": "?", "short_src": "?", "currentline": -1, "func": f}
    let w = L.where(f + 1)
    if w == nil:
        return nil
    return {"what": "Lua", "source": f"@{w[0]}", "short_src": w[0], "currentline": w[1], "linedefined": -1, "namewhat": ""}


func setup():
    for k, v in {"sub": L.sub, "byte": L.byte, "char": L.char, "upper": L.upper, "lower": L.lower, "reverse": L.reverse, "rep": L.rep, "len": L.len,
        "find": L.find, "match": L.match, "gmatch": s_gmatch, "gsub": L.gsub, "format": L.format}:
        strings[k] = v
    let g = {"_VERSION": "Lua 5.1", "print": b_print, "type": L.type, "tostring": L.tostring, "tonumber": L.tonumber, "assert": b_assert, "error": L.fail,
        "pcall": b_pcall, "xpcall": b_xpcall, "select": b_select, "pairs": b_pairs, "ipairs": b_ipairs, "next": L.next, "rawget": L.rawget,
        "rawset": L.rawset, "rawequal": L.rawequal, "setmetatable": L.setmetatable, "getmetatable": L.getmetatable, "unpack": L.unpack,
        "load": b_load, "loadstring": b_load, "loadfile": b_loadfile, "dofile": b_dofile, "require": b_require, "collectgarbage": b_collect,
        "setfenv": b_setfenv, "getfenv": b_getfenv, "module": func(...a): fail("module can only be called by its name, from Lua code"),
        "gcinfo": func(): L.ifloor(b_collect("count")), "newproxy": new_proxy, "string": strings}
    for k, v in g:
        G[k] = v
    G["_G"] = G
    G["table"] = {"insert": L.insert, "remove": L.remove, "concat": L.concat, "sort": L.sort, "maxn": t_maxn, "getn": t_getn,
        "foreach": t_foreach, "foreachi": t_foreachi, "move": t_move}
    G["math"] = {"floor": L.ifloor, "ceil": L.iceil, "fmod": L.fmod, "mod": L.fmod, "pi": mth.pi, "huge": mth.inf, "random": m_random, "randomseed": m_randomseed,
        "abs": L.abs, "sqrt": L.sqrt, "sin": L.sin, "cos": L.cos, "tan": L.tan, "asin": L.asin, "acos": L.acos, "atan": L.atan, "exp": L.exp, "log": L.log, "log10": L.log10, "sinh": L.sinh,
        "cosh": L.cosh, "tanh": L.tanh, "atan2": L.atan2, "deg": L.deg, "rad": L.rad, "pow": L.pow, "ldexp": L.ldexp, "frexp": L.frexp, "modf": L.modf, "max": L.max, "min": L.min}
    let bit = {"band": L.band, "bor": L.bor, "bxor": L.bxor, "bnot": L.bnot, "lshift": L.lshift, "rshift": L.rshift, "arshift": L.arshift, "rol": L.rol,
        "ror": L.ror, "tobit": L.tobit, "tohex": L.tohex, "bswap": L.bswap}
    G["bit"] = bit
    G["coroutine"] = {"create": co_create, "resume": co_resume, "yield": co_yield, "wrap": co_wrap, "status": co_status, "running": co_running,
        "isyieldable": func(): coroutine.current() != nil}
    G["os"] = {"time": o_time, "clock": o_clock, "date": o_date, "exit": o_exit, "getenv": o_getenv, "remove": o_remove, "difftime": func(a, b = 0): a - b, "tmpname": o_tmpname, "rename": o_rename,
        "execute": func(c = nil): 0 if c == nil else -1, "setlocale": func(l = nil, c = nil): "C" if l in [nil, "", "C"] else nil}
    G["io"] = {"write": i_write, "read": i_read, "open": i_open, "lines": i_lines, "stdout": stdout, "stderr": stdout}
    G["debug"] = {"traceback": d_traceback, "getinfo": d_getinfo, "getlocal": func(...a): nil, "sethook": func(...a): nil, "gethook": func(...a): nil,
        "getmetatable": L.getmetatable, "setmetatable": L.setmetatable}
    let jit = {"version": "LuaJIT 2.1 (Sprint)", "version_num": 20100, "os": "Linux", "arch": "x64", "status": func(): true, "on": func(...a): nil,
        "off": func(...a): nil, "flush": func(...a): nil, "opt": {"start": func(...a): nil}}
    G["jit"] = jit
    let loaded = {"_G": G, "bit": bit, "jit": jit}
    for k in ["string", "table", "math", "coroutine", "os", "io", "debug"]:
        loaded[k] = G[k]
    loaded["jit.opt"] = jit["opt"]
    package_of(G, loaded, "?.lua;?/init.lua")
    for k, v in G:
        if k != "_G" and k != "package":
            fresh[k] = v
setup()
