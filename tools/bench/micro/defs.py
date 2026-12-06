"""Micro-benchmark definitions: one operation per entry, each as a Sprint and a Lua source.
Each entry: name, group, n (loop trips), sp_defs, sp_setup, sp_body, lua_defs, lua_setup, lua_body.
Setup/body are written in the target language with no leading indentation; the runner wraps them in
`func main()` / `local function main()` around `for i in range(n)`, accumulating into `acc`."""
M = []
def add(name, group, n, sp_body, lua_body, sp_setup="", lua_setup="", sp_defs="", lua_defs=""):
    M.append(dict(name=name, group=group, n=n, sp_body=sp_body, lua_body=lua_body, sp_setup=sp_setup,
                  lua_setup=lua_setup, sp_defs=sp_defs, lua_defs=lua_defs))

N = 20000000
# ---- baseline and arithmetic
add("empty", "arith", N, "acc += 1", "acc = acc + 1")
add("int_arith", "arith", N, "acc = (acc + i * 3) % 1000003", "acc = (acc + i * 3) % 1000003")
add("int_div", "arith", N, "acc += (i // 7) % 13", "acc = acc + math.floor(i / 7) % 13")
add("float_arith", "arith", N, "x = x * 1.0000001 + 0.000001\nacc += x", "x = x * 1.0000001 + 0.000001\nacc = acc + x", "let x = 0.5", "local x = 0.5")
add("float_div_sqrt", "arith", N // 2, "acc += math.sqrt(i + 1.0) / 3.0", "acc = acc + math.sqrt(i + 1.0) / 3.0")
add("int_to_float", "arith", N, "acc += i * 0.5", "acc = acc + i * 0.5")
add("bit_ops", "arith", N, "acc = (acc ^ (i << 3)) & 16777215", "acc = bit.band(bit.bxor(acc, bit.lshift(i, 3)), 16777215)", lua_defs="local bit = require('bit')")
add("bit_rot_mix", "arith", N, "acc = ((acc << 5) | (acc >> 27)) & 4294967295\nacc = acc ^ i", "acc = bit.bxor(bit.rol(acc, 5), i)", lua_defs="local bit = require('bit')")
add("cmp_branch3", "control", N, "let m = i % 3\nif m == 0:\n    acc += 1\nelif m == 1:\n    acc += 2\nelse:\n    acc += 3",
    "local m = i % 3\nif m == 0 then acc = acc + 1 elseif m == 1 then acc = acc + 2 else acc = acc + 3 end")
add("and_or", "control", N, "if i % 2 == 0 and i % 3 == 0 or i % 5 == 0:\n    acc += 1", "if i % 2 == 0 and i % 3 == 0 or i % 5 == 0 then acc = acc + 1 end")
add("while_inner", "control", N // 4, "let j = 0\nwhile j < 4:\n    j += 1\n    acc += j", "local j = 0\nwhile j < 4 do j = j + 1; acc = acc + j end")
add("nested_for", "control", N // 8, "for j in range(8):\n    acc += j", "for j = 0, 7 do acc = acc + j end")
# ---- calls
add("call0", "call", N, "acc += f0()", "acc = acc + f0()", sp_defs="func f0():\n    return 1", lua_defs="local function f0() return 1 end")
add("call1", "call", N, "acc += f1(i)", "acc = acc + f1(i)", sp_defs="func f1(x):\n    return x + 1", lua_defs="local function f1(x) return x + 1 end")
add("call3", "call", N, "acc += f3(i, 2, 3)", "acc = acc + f3(i, 2, 3)", sp_defs="func f3(a, b, c):\n    return a + b + c", lua_defs="local function f3(a, b, c) return a + b + c end")
add("call_nil_ret", "call", N, "g0()", "g0()", sp_defs="func g0():\n    return nil", lua_defs="local function g0() return nil end")
add("call_default_arg", "call", N, "acc += fd(i)", "acc = acc + fd(i)", sp_defs="func fd(a, b = 2):\n    return a + b", lua_defs="local function fd(a, b) b = b or 2 return a + b end")
add("call_via_value", "call", N, "acc += apply(h, i)", "acc = acc + apply(h, i)", sp_setup="let h = f1", lua_setup="local h = f1",
    sp_defs="func f1(x):\n    return x + 1\nfunc apply(f, x):\n    return f(x)", lua_defs="local function f1(x) return x + 1 end\nlocal function apply(f, x) return f(x) end")
add("call_closure_upval", "call", N, "acc += inc()", "acc = acc + inc()", sp_setup="let c = 0\nfunc inc():\n    c += 1\n    return c", lua_setup="local c = 0\nlocal function inc() c = c + 1 return c end")
add("closure_create", "call", N // 2, "let f = func(): i\nacc += f()", "local f = function() return i end\nacc = acc + f()")
add("recursion_fib", "call", 4000, "acc += fib(15)", "acc = acc + fib(15)",
    sp_defs="func fib(n):\n    if n < 2:\n        return n\n    return fib(n - 1) + fib(n - 2)", lua_defs="local function fib(n) if n < 2 then return n end return fib(n-1) + fib(n-2) end")
add("recursion_deep", "call", 20000, "acc += depth(200)", "acc = acc + depth(200)",
    sp_defs="func depth(n):\n    if n == 0:\n        return 0\n    return 1 + depth(n - 1)", lua_defs="local function depth(n) if n == 0 then return 0 end return 1 + depth(n - 1) end")
add("tail_call", "call", 20000, "acc += tl(200, 0)", "acc = acc + tl(200, 0)",
    sp_defs="func tl(n, a):\n    if n == 0:\n        return a\n    return tl(n - 1, a + 1)", lua_defs="local function tl(n, a) if n == 0 then return a end return tl(n-1, a+1) end")
# ---- objects
CLS = "class P:\n    let x = 0\n    let y = 0\n    func init(self, x, y):\n        self.x = x\n        self.y = y\n    func get(self):\n        return self.x\n    func addx(self, d):\n        self.x += d\n        return self.x"
LCLS = "local P = {}\nP.__index = P\nfunction P.new(x, y) return setmetatable({x = x, y = y}, P) end\nfunction P:get() return self.x end\nfunction P:addx(d) self.x = self.x + d return self.x end"
add("method_call", "object", N, "acc += o.get()", "acc = acc + o:get()", "let o = P(3, 4)", "local o = P.new(3, 4)", CLS, LCLS)
add("method_call_arg", "object", N, "acc += o.addx(1) % 7", "acc = acc + o:addx(1) % 7", "let o = P(3, 4)", "local o = P.new(3, 4)", CLS, LCLS)
add("field_get", "object", N, "acc += o.x + o.y", "acc = acc + o.x + o.y", "let o = P(3, 4)", "local o = P.new(3, 4)", CLS, LCLS)
add("field_set", "object", N, "o.x = i % 100", "o.x = i % 100", "let o = P(3, 4)", "local o = P.new(3, 4)", CLS, LCLS)
add("field_rmw", "object", N, "o.x += 1\no.y = o.y + o.x % 3", "o.x = o.x + 1\no.y = o.y + o.x % 3", "let o = P(3, 4)", "local o = P.new(3, 4)", CLS, LCLS)
add("new_object", "alloc", N // 4, "let p = P(i, 2)\nacc += p.x", "local p = P.new(i, 2)\nacc = acc + p.x", "", "", CLS, LCLS)
POLY_SP = "class A:\n    func v(self):\n        return 1\nclass B:\n    func v(self):\n        return 2\nclass C:\n    func v(self):\n        return 3"
POLY_LUA = "local A = {} A.__index = A function A:v() return 1 end\nlocal B = {} B.__index = B function B:v() return 2 end\nlocal C = {} C.__index = C function C:v() return 3 end"
add("method_poly3", "object", N // 2, "acc += os[i % 3].v()", "acc = acc + os[i % 3 + 1]:v()", "let os = [A(), B(), C()]", "local os = {setmetatable({}, A), setmetatable({}, B), setmetatable({}, C)}", POLY_SP, POLY_LUA)
INH_SP = "class Base:\n    func v(self):\n        return 1\nclass Mid extends Base:\n    func w(self):\n        return 2\nclass Leaf extends Mid:\n    func z(self):\n        return 3"
INH_LUA = "local Base = {} Base.__index = Base function Base:v() return 1 end\nlocal Mid = setmetatable({}, {__index = Base}) Mid.__index = Mid function Mid:w() return 2 end\nlocal Leaf = setmetatable({}, {__index = Mid}) Leaf.__index = Leaf function Leaf:z() return 3 end"
add("method_inherited", "object", N, "acc += o.v()", "acc = acc + o:v()", "let o = Leaf()", "local o = setmetatable({}, Leaf)", INH_SP, INH_LUA)
# ---- native calls
add("native_len_array", "native", N, "acc += len(a)", "acc = acc + #a", "let a = [1, 2, 3, 4, 5]", "local a = {1, 2, 3, 4, 5}")
add("native_len_string", "native", N, "acc += len(s)", "acc = acc + #s", 'let s = "hello world"', 'local s = "hello world"')
add("native_sqrt", "native", N, "acc += math.sqrt(i)", "acc = acc + math.sqrt(i)")
add("native_floor", "native", N, "acc += math.floor(i * 0.37)", "acc = acc + math.floor(i * 0.37)")
add("native_abs_min_max", "native", N, "acc += math.abs(i - 100) + math.min(i, 50) + math.max(i, 50)", "acc = acc + math.abs(i - 100) + math.min(i, 50) + math.max(i, 50)")
add("native_sin", "native", N // 2, "acc += math.sin(i * 0.001)", "acc = acc + math.sin(i * 0.001)")
add("native_to_string", "native", N // 4, "acc += len(to_string(i))", "acc = acc + #tostring(i)")
add("native_type", "native", N, 'if type(i) == "int":\n    acc += 1', 'if type(i) == "number" then acc = acc + 1 end')
# ---- arrays
ARR = "let a = []\nfor k in range(1000):\n    a.append(k)"
LARR = "local a = {}\nfor k = 1, 1000 do a[k] = k - 1 end"
add("arr_get", "array", N, "acc += a[i % 1000]", "acc = acc + a[i % 1000 + 1]", ARR, LARR)
add("arr_set", "array", N, "a[i % 1000] = i", "a[i % 1000 + 1] = i", ARR, LARR)
add("arr_get_set", "array", N, "let k = i % 1000\na[k] = a[k] + 1", "local k = i % 1000 + 1\na[k] = a[k] + 1", ARR, LARR)
add("arr_append_pop", "array", N // 2, "a.append(i)\nacc += a.pop()", "a[#a + 1] = i\nacc = acc + table.remove(a)", ARR, LARR)
add("arr_for_in", "array", N // 1000, "for v in a:\n    acc += v", "for _, v in ipairs(a) do acc = acc + v end", ARR, LARR)
add("arr_for_index", "array", N // 1000, "for j in range(len(a)):\n    acc += a[j]", "for j = 1, #a do acc = acc + a[j] end", ARR, LARR)
add("arr_for_enum", "array", N // 1000, "for j, v in a:\n    acc += j + v", "for j, v in ipairs(a) do acc = acc + (j - 1) + v end", ARR, LARR)
add("arr_2d", "array", N, "acc += g[i % 32][(i // 32) % 32]", "acc = acc + g[i % 32 + 1][math.floor(i / 32) % 32 + 1]",
    "let g = []\nfor r in range(32):\n    let row = []\n    for c in range(32):\n        row.append(r + c)\n    g.append(row)",
    "local g = {}\nfor r = 1, 32 do local row = {} for c = 1, 32 do row[c] = r + c - 2 end g[r] = row end")
add("arr_float_rw", "array", N, "let k = i % 1000\nf[k] = f[k] * 0.999 + 0.5\nacc += f[k]", "local k = i % 1000 + 1\nf[k] = f[k] * 0.999 + 0.5\nacc = acc + f[k]",
    "let f = []\nfor k in range(1000):\n    f.append(k * 0.5)", "local f = {}\nfor k = 1, 1000 do f[k] = (k - 1) * 0.5 end")
add("arr_new_small", "alloc", N // 4, "let a = [i, i, i]\nacc += a[1]", "local a = {i, i, i}\nacc = acc + a[2]")
add("arr_slice", "array", N // 20, "let b = a.slice(10, 20)\nacc += len(b)", "local b = {unpack(a, 11, 20)}\nacc = acc + #b", ARR, LARR)
add("arr_map_filter", "array", N // 1000, "let b = a.map(func(x): x + 1)\nlet c = b.filter(func(x): x % 2 == 0)\nacc += len(c)",
    "local c = {} for _, x in ipairs(a) do local y = x + 1 if y % 2 == 0 then c[#c+1] = y end end\nacc = acc + #c", ARR, LARR)
add("arr_sort", "array", 300, "let b = a.slice(0, 1000)\nb.sort()\nacc += b[0]",
    "local b = {} for k = 1, 1000 do b[k] = a[k] end table.sort(b)\nacc = acc + b[1]",
    "let a = []\nlet s = 7\nfor k in range(1000):\n    s = (s * 16807) % 2147483647\n    a.append(s)",
    "local a = {}\nlocal s = 7\nfor k = 1, 1000 do s = (s * 16807) % 2147483647 a[k] = s end")
# ---- tables
add("tbl_str_get", "table", N, 'acc += t["b"] + t["c"]', 'acc = acc + t.b + t.c', 'let t = {"a": 1, "b": 2, "c": 3}', "local t = {a = 1, b = 2, c = 3}")
add("tbl_str_set", "table", N, 't["b"] = i % 100', 't.b = i % 100', 'let t = {"a": 1, "b": 2, "c": 3}', "local t = {a = 1, b = 2, c = 3}")
add("tbl_var_key_get", "table", N, "acc += t[keys[i % 8]]", "acc = acc + t[keys[i % 8 + 1]]",
    'let t = {"k0": 0, "k1": 1, "k2": 2, "k3": 3, "k4": 4, "k5": 5, "k6": 6, "k7": 7}\nlet keys = ["k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7"]',
    'local t = {k0 = 0, k1 = 1, k2 = 2, k3 = 3, k4 = 4, k5 = 5, k6 = 6, k7 = 7}\nlocal keys = {"k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7"}')
add("tbl_int_get", "table", N, "let v = t[i % 4096]\nif v != nil:\n    acc += v", "local v = t[i % 4096]\nif v ~= nil then acc = acc + v end",
    "let t = {}\nfor k in range(4096):\n    t[k] = k", "local t = {}\nfor k = 0, 4095 do t[k] = k end")
add("tbl_int_set_sparse", "table", N // 4, "t[(i * 7919) % 100003] = i", "t[(i * 7919) % 100003] = i", "let t = {}", "local t = {}")
add("tbl_count_incr", "table", N // 4, "let k = (i * 31) % 997\nlet v = t[k]\nif v == nil:\n    t[k] = 1\nelse:\n    t[k] = v + 1",
    "local k = (i * 31) % 997\nlocal v = t[k]\nif v == nil then t[k] = 1 else t[k] = v + 1 end", "let t = {}", "local t = {}")
add("tbl_for_in", "table", N // 1000, "for k, v in t:\n    acc += v", "for k, v in pairs(t) do acc = acc + v end",
    "let t = {}\nfor k in range(1000):\n    t[k] = k", "local t = {}\nfor k = 0, 999 do t[k] = k end")
add("tbl_new_small", "alloc", N // 4, 'let t = {"a": i, "b": 2}\nacc += t["a"]', "local t = {a = i, b = 2}\nacc = acc + t.a")
add("tbl_insert_delete", "table", N // 8, "t[i % 64] = i\nt[(i + 32) % 64] = nil", "t[i % 64] = i\nt[(i + 32) % 64] = nil", "let t = {}", "local t = {}")
# ---- strings
add("str_concat_small", "string", N // 4, 'let s = "a" .. to_string(i % 1000)\nacc += len(s)', 'local s = "a" .. tostring(i % 1000)\nacc = acc + #s')
add("str_index", "string", N, "acc += s[i % 26]", "acc = acc + s:byte(i % 26 + 1)", 'let s = "abcdefghijklmnopqrstuvwxyz"', 'local s = "abcdefghijklmnopqrstuvwxyz"')
add("str_slice", "string", N // 2, "let t = s.slice(i % 20, i % 20 + 4)\nacc += len(t)", "local t = s:sub(i % 20 + 1, i % 20 + 4)\nacc = acc + #t", 'let s = "abcdefghijklmnopqrstuvwxyz"', 'local s = "abcdefghijklmnopqrstuvwxyz"')
add("str_find", "string", N // 4, 'acc += s.find("lo w", 0)', 'acc = acc + s:find("lo w", 1, true) - 1', 'let s = "hello world, hello sprint"', 'local s = "hello world, hello sprint"')
add("str_eq", "string", N, 'if s == u:\n    acc += 1', 'if s == u then acc = acc + 1 end', 'let s = "hello world"\nlet u = "hello" .. " world"', 'local s = "hello world"\nlocal u = "hello" .. " world"')
add("str_cmp_lt", "string", N, 'if s < u:\n    acc += 1', 'if s < u then acc = acc + 1 end', 'let s = "apple"\nlet u = "banana"', 'local s = "apple"\nlocal u = "banana"')
add("str_join", "string", N // 1000, 'acc += len(parts.join(","))', 'acc = acc + #table.concat(parts, ",")',
    'let parts = []\nfor k in range(100):\n    parts.append("w" .. to_string(k))', 'local parts = {}\nfor k = 0, 99 do parts[k+1] = "w" .. tostring(k) end')
add("str_fstring", "string", N // 8, 'let s = f"{i}:{i % 7}"\nacc += len(s)', 'local s = i .. ":" .. (i % 7)\nacc = acc + #s')
add("str_char_loop", "string", N // 26, "for j in range(len(s)):\n    acc += s[j]", "for j = 1, #s do acc = acc + s:byte(j) end", 'let s = "abcdefghijklmnopqrstuvwxyz"', 'local s = "abcdefghijklmnopqrstuvwxyz"')
# ---- coroutine
add("co_resume_yield", "coroutine", N // 10, "acc += coroutine.resume(co)", "local _, v = coroutine.resume(co)\nacc = acc + v",
    "let co = coroutine.create(func(): gen())", "local co = coroutine.create(function() gen() end)",
    "import coroutine\nfunc gen():\n    let k = 0\n    while true:\n        yield k\n        k += 1", "local function gen() local k = 0 while true do coroutine.yield(k) k = k + 1 end end")
add("co_create_run", "coroutine", N // 100, "let c = coroutine.create(func(): one())\nacc += coroutine.resume(c)", "local c = coroutine.wrap(function() one() end)\nacc = acc + c()",
    sp_defs="import coroutine\nfunc one():\n    yield 1", lua_defs="local function one() coroutine.yield(1) end")
add("co_for_in", "coroutine", N // 10, "for v in coroutine.create(func(): three()):\n    acc += v", "for v in coroutine.wrap(function() three() end) do acc = acc + v end",
    sp_defs="import coroutine\nfunc three():\n    yield 1\n    yield 2\n    yield 3", lua_defs="local function three() coroutine.yield(1) coroutine.yield(2) coroutine.yield(3) end")
# ---- errors
add("try_nothrow", "error", N // 2, "try:\n    acc += 1\ncatch e:\n    acc += 2", "local ok = pcall(function() acc = acc + 1 end)")
add("try_throw", "error", N // 100, 'try:\n    throw error("E", "x")\ncatch e:\n    acc += 1', "local ok = pcall(error, 'x')\nacc = acc + 1")
# ---- misc: module variable access, module function call
add("global_rmw", "misc", N, "g += 1\nacc += g % 2", "g = g + 1\nacc = acc + g % 2", sp_defs="let g = 0", lua_defs="local g = 0")
add("gc_churn", "alloc", N // 20, "let b = [i, [i], {\"k\": i}]\nacc += len(b)", "local b = {i, {i}, {k = i}}\nacc = acc + #b")

# ================= batch 2: allocation that escapes (defeats LuaJIT's allocation sinking), more calls, strings, arrays, tables, control
RING = "let ring = []\nfor k in range(64):\n    ring.append(0)"
LRING = "local ring = {}\nfor k = 1, 64 do ring[k] = 0 end"
add("esc_array3", "alloc", N // 8, "ring[i % 64] = [i, i, i]\nacc += ring[i % 64][1]", "ring[i % 64 + 1] = {i, i, i}\nacc = acc + ring[i % 64 + 1][2]", RING, LRING)
add("esc_table2", "alloc", N // 8, 'ring[i % 64] = {"a": i, "b": 2}\nacc += ring[i % 64]["a"]', "ring[i % 64 + 1] = {a = i, b = 2}\nacc = acc + ring[i % 64 + 1].a", RING, LRING)
add("esc_object", "alloc", N // 8, "ring[i % 64] = P(i, 2)\nacc += ring[i % 64].x", "ring[i % 64 + 1] = P.new(i, 2)\nacc = acc + ring[i % 64 + 1].x", RING, LRING, CLS, LCLS)
add("esc_string", "alloc", N // 8, 'ring[i % 64] = "k" .. to_string(i)\nacc += len(ring[i % 64])', 'ring[i % 64 + 1] = "k" .. tostring(i)\nacc = acc + #ring[i % 64 + 1]', RING, LRING)
add("esc_closure", "alloc", N // 8, "ring[i % 64] = func(): i\nacc += ring[i % 64]()", "ring[i % 64 + 1] = function() return i end\nacc = acc + ring[i % 64 + 1]()", RING, LRING)
add("array_build16", "alloc", N // 32, "let b = []\nfor j in range(16):\n    b.append(j)\nacc += len(b)", "local b = {}\nfor j = 1, 16 do b[#b + 1] = j end\nacc = acc + #b")
add("table_build8", "alloc", N // 32, 'let t = {}\nfor j in range(8):\n    t["k" .. to_string(j)] = j\nacc += len(t)', 'local t = {}\nfor j = 0, 7 do t["k" .. j] = j end\nlocal c = 0 for _ in pairs(t) do c = c + 1 end\nacc = acc + c')
# calls
add("call_varargs", "call", N // 2, "acc += va(i, 1, 2)", "acc = acc + va(i, 1, 2)", sp_defs="func va(...r):\n    return len(r)", lua_defs="local function va(...) return select('#', ...) end")
add("call_spread", "call", N // 2, "acc += f3(...a3)", "acc = acc + f3(unpack(a3))", sp_setup="let a3 = [1, 2, 3]", lua_setup="local a3 = {1, 2, 3}", sp_defs="func f3(a, b, c):\n    return a + b + c", lua_defs="local function f3(a, b, c) return a + b + c end")
add("call_nested", "call", N, "acc += f1(f1(f1(i)))", "acc = acc + f1(f1(f1(i)))", sp_defs="func f1(x):\n    return x + 1", lua_defs="local function f1(x) return x + 1 end")
add("call_6args", "call", N, "acc += f6(i, 1, 2, 3, 4, 5)", "acc = acc + f6(i, 1, 2, 3, 4, 5)", sp_defs="func f6(a, b, c, d, e, f):\n    return a + b + c + d + e + f", lua_defs="local function f6(a, b, c, d, e, f) return a + b + c + d + e + f end")
add("call_multi_return", "call", N, "let r = mr(i)\nacc += r[0] + r[1]", "local a, b = mr(i)\nacc = acc + a + b", sp_defs="func mr(x):\n    return [x, 1]", lua_defs="local function mr(x) return x, 1 end")
add("call_mutual_rec", "call", 4000, "acc += ev(100)", "acc = acc + ev(100)", sp_defs="func ev(n):\n    if n == 0:\n        return 1\n    return od(n - 1)\nfunc od(n):\n    if n == 0:\n        return 0\n    return ev(n - 1)",
    lua_defs="local ev, od\nev = function(n) if n == 0 then return 1 end return od(n - 1) end\nod = function(n) if n == 0 then return 0 end return ev(n - 1) end")
add("call_early_return", "call", N, "acc += er(i)", "acc = acc + er(i)", sp_defs="func er(x):\n    if x % 2 == 0:\n        return 1\n    if x % 3 == 0:\n        return 2\n    return 3", lua_defs="local function er(x) if x % 2 == 0 then return 1 end if x % 3 == 0 then return 2 end return 3 end")
add("call_hof_arg", "call", N // 2, "acc += twice(f1, i)", "acc = acc + twice(f1, i)", sp_defs="func f1(x):\n    return x + 1\nfunc twice(f, x):\n    return f(f(x))", lua_defs="local function f1(x) return x + 1 end\nlocal function twice(f, x) return f(f(x)) end")
# objects
add("obj_chain_get", "object", N, "acc += o.n.m.v", "acc = acc + o.n.m.v", "let o = Outer()", "local o = Outer.new()",
    "class Inner:\n    let v = 5\nclass Mid:\n    let m = nil\n    func init(self):\n        self.m = Inner()\nclass Outer:\n    let n = nil\n    func init(self):\n        self.n = Mid()",
    "local Inner = {} Inner.__index = Inner\nlocal Mid = {} Mid.__index = Mid\nlocal Outer = {} Outer.__index = Outer\nfunction Outer.new() local o = setmetatable({}, Outer) o.n = setmetatable({}, Mid) o.n.m = setmetatable({v = 5}, Inner) return o end")
add("obj_method_chain", "object", N, "acc += o.addx(1).get_one()", "acc = acc + o:addx2(1):get_one()", "let o = Chain(1)", "local o = Chain.new(1)",
    "class Chain:\n    let x = 0\n    func init(self, x):\n        self.x = x\n    func addx(self, d):\n        self.x = (self.x + d) % 1000\n        return self\n    func get_one(self):\n        return self.x",
    "local Chain = {} Chain.__index = Chain function Chain.new(x) return setmetatable({x = x}, Chain) end\nfunction Chain:addx2(d) self.x = (self.x + d) % 1000 return self end function Chain:get_one() return self.x end")
# strings
S26 = 'let s = "  hello, world, hello sprint  "'
add("str_upper", "string", N // 8, "let u = s.upper()\nacc += len(u)", "local u = s:upper()\nacc = acc + #u", S26, 'local s = "  hello, world, hello sprint  "')
add("str_split", "string", N // 16, 'let p = s.split(",")\nacc += len(p)', 'local p = {}\nfor w in s:gmatch("[^,]+") do p[#p + 1] = w end\nacc = acc + #p', S26, 'local s = "  hello, world, hello sprint  "')
add("str_replace", "string", N // 16, 'let r = s.replace("l", "L")\nacc += len(r)', 'local r = s:gsub("l", "L")\nacc = acc + #r', S26, 'local s = "  hello, world, hello sprint  "')
add("str_contains", "string", N // 4, 'if s.contains("sprint"):\n    acc += 1', 'if s:find("sprint", 1, true) then acc = acc + 1 end', S26, 'local s = "  hello, world, hello sprint  "')
add("str_starts_with", "string", N // 2, 'if s.starts_with("  he"):\n    acc += 1', 'if s:sub(1, 4) == "  he" then acc = acc + 1 end', S26, 'local s = "  hello, world, hello sprint  "')
add("str_trim", "string", N // 8, "let u = s.trim()\nacc += len(u)", 'local u = s:match("^%s*(.-)%s*$")\nacc = acc + #u', S26, 'local s = "  hello, world, hello sprint  "')
add("str_repeat", "string", N // 8, "let u = s.repeat(3)\nacc += len(u)", "local u = s:rep(3)\nacc = acc + #u", 'let s = "abc"', 'local s = "abc"')
add("str_to_int", "string", N // 4, "acc += to_int(s)", "acc = acc + tonumber(s)", 'let s = "12345"', 'local s = "12345"')
add("str_build_loop", "string", N // 64, 'let b = ""\nfor j in range(16):\n    b = b .. "x"\nacc += len(b)', 'local b = ""\nfor j = 1, 16 do b = b .. "x" end\nacc = acc + #b')
add("str_codepoint_sum", "string", N // 64, "for c in s.codepoints():\n    acc += c", "for j = 1, #s do acc = acc + s:byte(j) end", 'let s = "hello sprint world"', 'local s = "hello sprint world"')
# arrays
add("arr_index_of", "array", N // 100, "acc += a.index_of(700)", "local r = -1 for j = 1, #a do if a[j] == 700 then r = j - 1 break end end\nacc = acc + r", ARR, LARR)
add("arr_reverse", "array", N // 1000, "a.reverse()\nacc += a[0]", "for j = 1, 500 do a[j], a[1001 - j] = a[1001 - j], a[j] end\nacc = acc + a[1]", ARR, LARR)
add("arr_extend_copy", "array", N // 1000, "let b = a.copy()\nb.extend(a)\nacc += len(b)", "local b = {} for j = 1, #a do b[j] = a[j] end for j = 1, #a do b[#b + 1] = a[j] end\nacc = acc + #b", ARR, LARR)
add("arr_insert_front", "array", N // 64, "b.insert(0, i)\nacc += b.pop()", "table.insert(b, 1, i)\nacc = acc + table.remove(b)", "let b = []\nfor k in range(32):\n    b.append(k)", "local b = {}\nfor k = 1, 32 do b[k] = k end")
add("arr_each_closure", "array", N // 1000, "a.each(func(x): acc2(x))\nacc += 1", "for _, x in ipairs(a) do acc2(x) end\nacc = acc + 1", ARR, LARR, "func acc2(x):\n    return x", "local function acc2(x) return x end")
add("arr_reduce", "array", N // 1000, "acc += a.reduce(func(s, x): s + x, 0)", "local s = 0 for _, x in ipairs(a) do s = s + x end\nacc = acc + s", ARR, LARR)
add("arr_comprehension", "array", N // 1000, "let b = [x * 2 for x in a]\nacc += len(b)", "local b = {} for j, x in ipairs(a) do b[j] = x * 2 end\nacc = acc + #b", ARR, LARR)
add("arr_sort_cmp", "array", 300, "let b = a.slice(0, 1000)\nb.sort(func(x, y): x > y)\nacc += b[0] % 7", "local b = {} for k = 1, 1000 do b[k] = a[k] end table.sort(b, function(x, y) return x > y end)\nacc = acc + b[1] % 7",
    "let a = []\nlet s = 7\nfor k in range(1000):\n    s = (s * 16807) % 2147483647\n    a.append(s)", "local a = {}\nlocal s = 7\nfor k = 1, 1000 do s = (s * 16807) % 2147483647 a[k] = s end")
add("arr_sum_builtin", "array", N // 1000, "acc += itertools.sum(a)", "local s = 0 for _, x in ipairs(a) do s = s + x end\nacc = acc + s", ARR, LARR, "import itertools")
add("arr_nested_loop_2d", "array", N // 1024, "for r in range(32):\n    let row = g[r]\n    for c in range(32):\n        acc += row[c]", "for r = 1, 32 do local row = g[r] for c = 1, 32 do acc = acc + row[c] end end",
    "let g = []\nfor r in range(32):\n    let row = []\n    for c in range(32):\n        row.append(r + c)\n    g.append(row)", "local g = {}\nfor r = 1, 32 do local row = {} for c = 1, 32 do row[c] = r + c - 2 end g[r] = row end")
# tables
TB = 'let t = {}\nfor k in range(64):\n    t["k" .. to_string(k)] = k'
LTB = 'local t = {}\nfor k = 0, 63 do t["k" .. k] = k end'
add("tbl_keys_iter", "table", N // 1000, "for k in table.keys(t):\n    acc += 1", "for k in pairs(t) do acc = acc + 1 end", "import table\n".join(["", ""]) + TB, LTB)
add("tbl_nested_get", "table", N, 'acc += t["a"]["b"]', "acc = acc + t.a.b", 'let t = {"a": {"b": 3}}', "local t = {a = {b = 3}}")
add("tbl_get_miss", "table", N, 'if t["zz"] == nil:\n    acc += 1', 'if t.zz == nil then acc = acc + 1 end', 'let t = {"a": 1, "b": 2}', "local t = {a = 1, b = 2}")
add("tbl_has_key", "table", N // 2, 'if has(t, "b"):\n    acc += 1', 'if t.b ~= nil then acc = acc + 1 end', 'let t = {"a": 1, "b": 2}', "local t = {a = 1, b = 2}")
add("tbl_float_key", "table", N // 4, "t[i % 64 + 0.5] = i\nacc += 1", "t[i % 64 + 0.5] = i\nacc = acc + 1", "let t = {}", "local t = {}")
add("tbl_str_dyn_key", "table", N // 8, 'let k = "k" .. to_string(i % 64)\nacc += t[k]', 'local k = "k" .. (i % 64)\nacc = acc + t[k]', TB, LTB)
# control / misc
add("destructure", "control", N, "let [p, q] = pair\nacc += p + q", "local p, q = pair[1], pair[2]\nacc = acc + p + q", "let pair = [3, 4]", "local pair = {3, 4}")
add("while_break_continue", "control", N // 8, "let j = 0\nwhile true:\n    j += 1\n    if j % 2 == 0:\n        continue\n    if j > 7:\n        break\n    acc += j", "local j = 0\nwhile true do j = j + 1 if j % 2 ~= 0 then if j > 7 then break end acc = acc + j end end")
add("range_step", "control", N // 8, "for j in range(0, 16, 2):\n    acc += j", "for j = 0, 15, 2 do acc = acc + j end")
add("int_overflow_check_mul", "arith", N, "acc = (acc * 3 + 1) % 1000003", "acc = (acc * 3 + 1) % 1000003")
add("to_int_float", "arith", N, "acc += to_int(i * 0.75)", "acc = acc + math.floor(i * 0.75)")
add("to_float_int", "arith", N, "acc += to_float(i) * 0.5", "acc = acc + i * 0.5")
add("neg_mod", "arith", N, "acc += (0 - i) % 7", "acc = acc + (0 - i) % 7")
add("float_cmp_branch", "control", N, "let x = i * 0.001\nif x < 100.0:\n    acc += 1\nelif x < 1000.0:\n    acc += 2\nelse:\n    acc += 3", "local x = i * 0.001\nif x < 100.0 then acc = acc + 1 elseif x < 1000.0 then acc = acc + 2 else acc = acc + 3 end")
add("module_var_read", "misc", N, "acc += K1 + K2", "acc = acc + K1 + K2", sp_defs="let K1 = 3\nlet K2 = 4", lua_defs="local K1 = 3\nlocal K2 = 4")
add("module_func_math_pair", "misc", N, "acc += math.floor(math.sqrt(i))", "acc = acc + math.floor(math.sqrt(i))")
