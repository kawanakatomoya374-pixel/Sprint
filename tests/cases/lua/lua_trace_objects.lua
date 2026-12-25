-- objects with metatables in hot loops: what a trace builds, leaves out and forwards must not show
local V = {} V.__index = V
local function new(x, y) return setmetatable({x = x, y = y}, V) end
V.__add = function(a, b) return new(a.x + b.x, a.y + b.y) end
V.__sub = function(a, b) return new(a.x - b.x, a.y - b.y) end
V.__mul = function(a, k) if type(a) == "number" then return new(a * k.x, a * k.y) end return new(a.x * k, a.y * k) end
V.__div = function(a, k) return new(a.x / k, a.y / k), "surplus" end
V.__mod = function(a, k) return a.x % k end
function V:len2() return self.x * self.x + self.y * self.y end
function V.dot(a, b) return a.x * b.x + a.y * b.y end
local function show(name, ...) local t = {...} for i = 1, #t do t[i] = type(t[i]) == "table" and "(" .. t[i].x .. "," .. t[i].y .. ")" or tostring(t[i]) end print(name, table.concat(t, " ")) end

do -- a vector carried round the loop, with temporaries
    local p, v = new(0, 0), new(1, 0.5)
    for i = 1, 500 do p = p + v * 2 - v end
    show("carried", p, getmetatable(p) == V)
end
do -- several names for one object: identity must hold
    local a, keep, same = new(0, 0), {}, 0
    for i = 1, 300 do local n = a + new(1, 1) keep[i] = n if keep[i] == n and rawequal(keep[i], n) then same = same + 1 end a = n end
    keep[300].x = -7
    show("identity", a, same, keep[1], keep[299], #keep)
end
do -- number on the left, division whose function gives two values, modulo giving a number
    local p, s = new(3, 4), 0
    for i = 1, 300 do p = 2 * p / 2 s = s + p % 2 end
    show("sides", p, s)
end
do -- write then read back in the same trip, through the table and through a second name of it
    local t, u, s = {}, nil, 0
    u = t
    for i = 1, 300 do t[i] = new(i, 0) t[i].y = i * 2 s = s + u[i]:len2() + t[i].x end
    show("readback", t[300], s)
end
do -- two tables that become the same one
    local a, b, s = {}, {}, 0
    for i = 1, 400 do if i == 200 then b = a end a[i] = new(i, 1) b[i] = new(-i, 2) s = s + a[i].x end
    show("alias", s, a[400], b[400], a[199])
end
do -- the constructor idiom, a field added later, a field missing in the class
    local C = {} C.__index = C C.kind = "c"
    local n, k = 0, 0
    for i = 1, 300 do local o = setmetatable({}, C) o.a = i o.b = o.a * 2 o.a = o.a + 1 n = n + o.a + o.b if o.none == nil and o.kind == "c" then k = k + 1 end end
    show("ctor", n, k)
end
do -- keys in the order they were given
    local last
    for i = 1, 300 do local o = {} o.z = i o.a = 1 o.m = {q = i} last = o end
    local ks = {} for k in pairs(last) do ks[#ks + 1] = k end table.sort(ks)
    show("keys", table.concat(ks, ","), last.z, last.m.q)
end
do -- __newindex and a metatable that changes on the way
    local log, W = 0, {} W.__newindex = function(t, k, v) log = log + 1 rawset(t, k, v * 10) end
    local s = 0
    for i = 1, 300 do local o = setmetatable({a = 1}, W) o.b = i o.a = 2 s = s + o.b + o.a end
    show("newindex", log, s)
end
do
    local A, B = {__index = {v = 1}}, {__index = {v = 100}}
    local os, s = {}, 0
    for i = 1, 200 do os[i] = setmetatable({}, i % 3 == 0 and B or A) end
    for r = 1, 5 do for i = 1, 200 do s = s + os[i].v end if r == 3 then A.__index = {v = 7} end end
    show("classes", s)
end
do -- the operator replaced while the loop runs; an operand that turns into a number
    local p = new(1, 1)
    local old = V.__add
    for i = 1, 400 do if i == 300 then V.__add = function(a, b) return new(a.x - b.x, 9) end end p = p + new(1, 2) end
    V.__add = old
    show("replaced", p)
    local q, s = {}, 0
    for i = 1, 200 do q[i] = i % 50 == 0 and i or new(i, i) end
    for r = 1, 3 do for i = 1, 200 do local z = q[i] * new(2, 3).x s = s + (type(z) == "table" and z.x or z) end end
    show("mixed", s)
end
do -- calls whose last argument is a call; too few and too many arguments
    local function two(a) return a, a + 1 end
    local function one(a) return a * 2 end
    local function f(a, b, c) return a + (b or 100) + (c or 1000) end
    local s = 0
    for i = 1, 300 do s = s + f(two(i)) + f(one(i)) + f(1, two(i)) + f(1, 2, two(i)) + new(1, 2):dot(new(one(i), 1)) end
    show("spread", s)
end
do -- failing in the middle of a hot loop leaves everything consistent
    local t, n = {}, 0
    local ok, e = pcall(function() for i = 1, 300 do t[i] = new(i, i) n = i if i == 250 then t[i] = t[i] + 1 end end end)
    show("error", ok, type(e), n, #t, t[250])
end
do -- lists: ipairs-like loops with t[k] = nil and conditional writes
    local q, h, t2, s = {}, 1, 0, 0
    for i = 1, 500 do t2 = t2 + 1 q[t2] = i if i > 20 then s = s + q[h] q[h] = nil h = h + 1 end end
    local c = {} for i = 1, 300 do c[i] = i if i % 7 == 0 then c[i] = -1 end s = s + c[i] end
    show("queue", s, t2 - h, tostring(q[1]), q[h])
end
do -- wide keys
    local big = {a1=1,a2=2,a3=3,a4=4,a5=5,a6=6,a7=7,a8=8,a9=9,a10=10}
    for i = 1, 300 do big.a7 = big.a7 + 1 big.a9 = big.a9 + big.a10 big.a10 = big.a1 end
    show("wide", big.a7, big.a9, big.a10)
end
do -- bits and large integers
    local x, y = 42, 0
    for i = 1, 300 do x = (x * 1103515245 + 12345) % 2147483648 y = bit.bxor(y, bit.rol(x, i % 32), bit.arshift(x, 3), bit.lshift(x, 35), bit.bnot(i)) end
    show("bits", x, y, bit.tobit(2^31), bit.rshift(-1, 28), bit.ror(1, 1))
    local s, b = 0, 0
    for i = 1, 300 do local str = "k" .. i s = s + str:byte(2) + (str:byte(9) or 1) b = b + #str end
    show("bytes", s, b)
end
