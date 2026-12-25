-- tables that live from one turn of a loop to the next only as their values
local V = {} V.__index = V
local function new(x, y) return setmetatable({x = x, y = y}, V) end
V.__add = function(a, b) return new(a.x + b.x, a.y + b.y) end
V.__mul = function(a, k) return new(a.x * k, a.y * k) end
function V:len() return self.x * self.x + self.y * self.y end
local p, v = new(0, 0), new(1, 2)
local first = p
local s = 0
for i = 1, 500 do p = p + v * 0.5 s = s + p:len() end
print(p.x, p.y, s, first.x, first ~= p, getmetatable(p) == V)
-- the table before the loop has another name, and the loop writes to it
local a = {x = 1, y = 2} local b = a
for i = 1, 300 do a.x = a.x + 1 a = {x = a.x, y = i} end
print(a.x, a.y, b.x, b.y)
-- two names
local c = {n = 0} local d = c
for i = 1, 300 do c = {n = d.n + 1} d = c end
c.n = 7 print(c.n, d.n, c == d)
-- leaving in the middle, whole numbers that become fractions, another order of names
local q = {k = 0, w = 1}
for i = 1, 1000 do q = {k = q.k + (i > 700 and 0.5 or 1), w = i} if q.k > 750.2 then break end end
print(q.k, q.w)
local r = {u = 1, t = 2}
for i = 1, 400 do if i % 50 == 0 then r = {t = r.u, u = r.t} else r = {u = r.u + 1, t = r.t - 1} end end
print(r.u, r.t)
-- another metatable, one more name, a name that goes
local W = setmetatable({}, {__index = V}) W.__index = W
local e = new(1, 1)
for i = 1, 400 do e = setmetatable({x = e.x + 1, y = e.y}, i % 100 == 0 and W or V) if i == 250 then e.z = 5 end if i == 350 then e.y = nil e.y = 3 end end
print(e.x, e.y, e.z, getmetatable(e) == W, e:len())
-- names nobody has, in a table without a metatable and in one without __index
local bare, half, miss = {a = 1}, setmetatable({a = 1}, {}), 0
for i = 1, 300 do if not bare.b then miss = miss + 1 end if half.b == nil then miss = miss + 1 end if i == 200 then bare.b = 1 end if i == 250 then getmetatable(half).__index = {b = 2} end end
print(miss)
-- the smallest and largest of several, whole numbers and fractions
local m1, m2 = 0, 0
for i = 1, 300 do m1 = m1 + math.min(i, 150.5, 200) m2 = m2 + math.max(i % 7, 2.5, i % 3) end
print(m1, m2, math.min(3, 1, 2), math.max(1, 2, unpack({7, 8})))
-- a write that not every turn makes
local best = {} for i = 0, 50 do best[i] = 0 end
for i = 1, 20 do for j = 50, i % 7 + 1, -1 do local t = best[j - (i % 7 + 1)] + i if t > best[j] then best[j] = t end end end
print(best[50], best[1], best[9])
