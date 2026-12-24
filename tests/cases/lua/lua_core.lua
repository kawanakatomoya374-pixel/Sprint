-- Lua 5.1 / LuaJIT behaviour; the expected output was compared with LuaJIT 2.1 (only the wording of some error messages differs)
-- classes, inheritance, metamethods
local Base = {} Base.__index = Base
function Base.new(n) local o = setmetatable({}, Base) o.n = n return o end
function Base:get() return self.n end
local Der = setmetatable({}, {__index = Base, __call = function(c, n) local o = Base.new(n) return setmetatable(o, c) end}) Der.__index = Der
function Der:twice() return self:get() * 2 end
Der.__tostring = function(s) return "Der(" .. s.n .. ")" end
Der.__add = function(a, b) return Der(a.n + b.n) end
Der.__eq = function(a, b) return a.n == b.n end
Der.__lt = function(a, b) return a.n < b.n end
Der.__le = function(a, b) return a.n <= b.n end
Der.__concat = function(a, b) return tostring(a) .. "|" .. tostring(b) end
Der.__unm = function(a) return Der(-a.n) end
Der.__len = function(a) return 77 end
local a, b = Der(3), Der(4)
print(a:twice(), tostring(a + b), a == b, a == Der(3), a < b, a <= b, a > b, a .. b, a .. "s", tostring(-a), a ~= b)
-- newindex / index functions
local log = {}
local p = setmetatable({}, {__index = function(t, k) return k .. "?" end, __newindex = function(t, k, v) rawset(t, k, v * 2) log[#log + 1] = k end})
p.x = 5 p.x = 6 p.y = 1
print(p.x, p.y, p.zzz, table.concat(log, ","), rawget(p, "q"))
local store = {} local q = setmetatable({}, {__newindex = store}) q.a = 1 print(rawget(q, "a"), store.a)
-- varargs and multiple results
local function f(...) return ... end
local function g() return 1, 2, 3 end
print(f(), (g()), f(g()), #{g(), g()})
print((f(1, 2)), #{f(1, 2, 3)}, select(-1, 1, 2, 3))
local t = {g(), x = 1, g()} print(#t, t[1], t[2], t[4])
local x, y, z, w = g() print(x, y, z, w)
local function none() end print(#{none()}, (none()))
-- strings
print(("abc"):rep(3, "-"), ("Hello"):byte(1, -1)) print(string.char(72, 105), ("hello world"):gsub("o", {o = "0"}))
print(("hello"):gsub("l+", function(s) return #s end), ("abc"):gsub("", "-"), ("a,b,,c"):gsub(",", ";", 2))
print(string.find("a.b", ".", 1, true), string.find("abc", "b()"), ("x=1, y=2"):match("y=(%d)"), ("  trim "):match("^%s*(.-)%s*$") .. "|")
print(string.format("%q %5d|%-5d|%05.1f %s %s %c %x %g %i", 'a"b\n', 42, 42, 3.14159, nil, true, 65, 255, 0.1, 3))
print(("%bxy"):len(), ("f(a(b)c)d"):match("%b()"), ("THE (quick) fox"):find("%((%a+)%)"), ("key = value"):match("^(%w+)%s*=%s*(%w+)$"))
print(("x"):upper():lower(), #"\0a\255", "\65\066\x43\z
   D", 'single \'q\'', [[
long
string]], [==[a]]b]==])
print(tostring(1e15), 1e100, 0.1, 1/3, -1.5, 100000000000000, 2^53, 1e14, 123456789012345678)
print(10 / 2, 3 % -2, -3 % 2, 5.5 % 2, -5.5 % 2, 2^-1, 1/0, -1/0, "10" + 5, "3" * "4", 10 .. 20)
print(math.floor(-3.5), math.ceil(3.2), math.max(1, 5, 3), math.min(2, 0), math.abs(-3), math.fmod(-7, 3), math.huge, math.sqrt(2), math.pi)
print(math.modf(3.7), math.modf(-3.7), math.pow(2, 3), math.floor(2^31 + 0.5), tonumber("ff", 16), tonumber("z", 36), tonumber("abc"), tonumber(""), tonumber("1e2"))
print(bit.band(0xff, 0x0f), bit.bor(1, 6), bit.bxor(5, 1), bit.lshift(1, 31), bit.rshift(-1, 28), bit.arshift(-8, 1), bit.bnot(0), bit.tohex(255), bit.rol(0x12345678, 8))
-- tables
local s = {} for i = 1, 10 do s[i] = i * i end table.insert(s, 1, 0) table.remove(s, 5) table.remove(s) print(#s, table.concat(s, " "), table.concat({}, "x"), table.concat({1, 2, 3}, ", ", 2, 3))
local words = {"banana", "apple", "Cherry", "date"} table.sort(words) print(table.concat(words, " ")) table.sort(words, function(a, b) return a:lower() > b:lower() end) print(table.concat(words, " "))
local cnt = 0 for k, v in pairs({1, 2, 3, a = 1, b = 2, [2.5] = 3}) do cnt = cnt + 1 end print(cnt, next({}), next({5}))
local del = {} for i = 1, 20 do del[i] = i del["k" .. i] = i end for k, v in pairs(del) do if v % 2 == 0 then del[k] = nil end end cnt = 0 for k in pairs(del) do cnt = cnt + 1 end print(cnt)
local h = {} h[1] = 1 h[2] = 2 h[3] = 3 h[3] = nil print(#h) h[#h + 1] = "n" print(#h, h[3])
local nested = {a = {b = {c = {1, 2, {d = "deep"}}}}} print(nested.a.b.c[3].d, #nested.a.b.c)
-- closures and loops
local fs = {} for i = 1, 3 do local j = i * 10 fs[i] = function() j = j + 1 return i, j end end print(fs[1](), fs[1](), fs[2](), fs[3]())
local function counter() local n = 0 return function() n = n + 1 return n end end local c1, c2 = counter(), counter() print(c1(), c1(), c2())
for i = 1, 0 do print("never") end for i = 1.0, 2, 0.5 do io.write(i, " ") end for i = 3, 1, -1 do io.write(i, " ") end print()
local k = 0 while k < 10 do k = k + 1 if k == 3 then goto cont end if k > 5 then break end io.write(k, " ") ::cont:: end print()
for _, r in ipairs({1, 2, nil, 4}) do io.write(r, " ") end print()
local r = 0 repeat local done = r >= 3 r = r + 1 until done print(r)
-- errors
print(pcall(error)) print(pcall(error, "msg")) print(type(select(2, pcall(error, {1})))) local ok, e = pcall(function() error("lvl1") end) print(ok, (e:gsub("^.-:(%d+):", "L%1:")))
print(select("#", pcall(function() return nil, nil end)), xpcall(function() error("E", 0) end, function(m) return "H" .. m end))
print(pcall(string.rep)) print(pcall(function() return #nil end)) print(pcall(function() return {} < {} end)) print(pcall(function() return 1 < "2" end))
print(pcall(function() return {} .. "x" end)) print(pcall(function() return nil + 1 end)) print(pcall(function() local t = {} t[nil] = 1 end))
print(pcall(setmetatable, 1, {})) local prot = setmetatable({}, {__metatable = "locked"}) print(getmetatable(prot), pcall(setmetatable, prot, {})) print(getmetatable("").__index == string)
-- coroutines
local co = coroutine.create(function(a, b) local c = coroutine.yield(a + b) local d, e = coroutine.yield(c * 2) return d + e, "fin" end)
print(coroutine.resume(co, 1, 2)) print(coroutine.status(co), coroutine.resume(co, 10)) print(coroutine.resume(co, 3, 4)) print(coroutine.status(co), coroutine.resume(co))
local gen = coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i) end end) for v in gen do io.write(v, ",") end print()
print(coroutine.resume(coroutine.create(function() error("in co", 0) end)))
-- load
print(load("return 1 + 1")(), load("syntax error here"), loadstring("local a, b = ... return b, a")(1, 2)) glob = 5 print(load("glob = glob + 1 return glob")(), glob, _G.glob, _G["print"] == print)
local env = {} do local a = 1 do local a = 2 env.i = a end env.o = a end print(env.i, env.o)
local i, arr = 1, {} i, arr[i] = i + 1, 20 print(i, arr[1], arr[2]) local m, n = 1, 2 m, n = n, m print(m, n)
print(type(print), type(nil), type({}), type("x"), type(2), type(print) == "function", type(co))
-- metamethods keep working after collections; a table made by arithmetic still compares with __eq
local M = {__index = function(t, k) return k .. "!" end} M.__eq = function() return true end M.__add = function() return setmetatable({}, M) end
local v1, v2 = setmetatable({}, M), setmetatable({}, M)
for _ = 1, 3 do local junk = {} for i2 = 1, 20000 do junk[i2] = {i2} end collectgarbage() end
print(v1.foo, v1 == v2, v1 ~= v2, v1 + v2 == v2 + v1)
-- an environment of its own for a loaded chunk
print(load("return x, print", "n", "t", {x = 5})())
local f2 = loadstring("made = 3; return tostring ~= nil, z") local e2 = {z = 9} setfenv(f2, e2) print(f2()) print(e2.made, made, getfenv(f2) == e2, getfenv() == _G)
-- a long table constructor
local long = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65}
print(#long, long[65])
-- fields that change from integer to float in hot code
local pts = {} for i2 = 1, 200 do pts[i2] = {x = i2, v = 1} end
for _ = 1, 100 do for i2 = 1, #pts do local q2 = pts[i2] q2.x = q2.x + q2.v * 0.5 end end print(pts[1].x, pts[200].x)
-- callbacks get exactly as many arguments as they declare
print(("abc"):gsub("%w", function() return "." end)) local w2 = {3, 1, 2} table.sort(w2, function(a2, b2, c2) assert(c2 == nil) return a2 < b2 end) print(table.concat(w2, " "))
print(pcall(function(a2, b2) return a2, b2 end, 1)) print(select("#", (function(...) return ... end)(nil, nil)))
