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
INH_SP = "class Base:\n    func v(self):\n        return 1\nclass Mid(Base):\n    func w(self):\n        return 2\nclass Leaf(Mid):\n    func z(self):\n        return 3"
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
add("arr_for_enum", "array", N // 1000, "for j, v in a:\n    acc += j + v", "for j, v in ipairs(a) do acc = acc + j + v end", ARR, LARR)
add("arr_2d", "array", N, "acc += g[i % 32][(i // 32) % 32]", "acc = acc + g[i % 32 + 1][math.floor(i / 32) % 32 + 1]",
    "let g = []\nfor r in range(32):\n    let row = []\n    for c in range(32):\n        row.append(r + c)\n    g.append(row)",
    "local g = {}\nfor r = 1, 32 do local row = {} for c = 1, 32 do row[c] = r + c - 2 end g[r] = row end")
add("arr_float_rw", "array", N, "let k = i % 1000\nf[k] = f[k] * 0.999 + 0.5\nacc += f[k]", "local k = i % 1000 + 1\nf[k] = f[k] * 0.999 + 0.5\nacc = acc + f[k]",
    "let f = []\nfor k in range(1000):\n    f.append(k * 0.5)", "local f = {}\nfor k = 1, 1000 do f[k] = (k - 1) * 0.5 end")
add("arr_new_small", "alloc", N // 4, "let a = [i, i, i]\nacc += a[1]", "local a = {i, i, i}\nacc = acc + a[2]")
add("arr_slice", "array", N // 20, "let b = a.slice(10, 20)\nacc += len(b)", "local b = {table.unpack(a, 11, 20)}\nacc = acc + #b", ARR, LARR)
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
add("str_find", "string", N // 4, 'acc += s.find("lo w", 0)', 'acc = acc + s:find("lo w", 1, true)', 'let s = "hello world, hello sprint"', 'local s = "hello world, hello sprint"')
add("str_eq", "string", N, 'if s == u:\n    acc += 1', 'if s == u then acc = acc + 1 end', 'let s = "hello world"\nlet u = "hello" .. " world"', 'local s = "hello world"\nlocal u = "hello" .. " world"')
add("str_cmp_lt", "string", N, 'if s < u:\n    acc += 1', 'if s < u then acc = acc + 1 end', 'let s = "apple"\nlet u = "banana"', 'local s = "apple"\nlocal u = "banana"')
add("str_join", "string", N // 1000, 'acc += len(parts.join(","))', 'acc = acc + #table.concat(parts, ",")',
    'let parts = []\nfor k in range(100):\n    parts.append("w" .. to_string(k))', 'local parts = {}\nfor k = 0, 99 do parts[k+1] = "w" .. tostring(k) end')
add("str_fstring", "string", N // 8, 'let s = f"{i}:{i % 7}"\nacc += len(s)', 'local s = i .. ":" .. (i % 7)\nacc = acc + #s')
add("str_char_loop", "string", N // 26, "for j in range(len(s)):\n    acc += s[j]", "for j = 1, #s do acc = acc + s:byte(j) end", 'let s = "abcdefghijklmnopqrstuvwxyz"', 'local s = "abcdefghijklmnopqrstuvwxyz"')
# ---- coroutine
add("co_resume_yield", "coroutine", N // 10, "acc += coroutine.resume(co)", "acc = acc + coroutine.resume(co)",
    "let co = coroutine.create(func(): gen())", "local co = coroutine.wrap(function() gen() end)",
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
