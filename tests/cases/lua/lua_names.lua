-- tables written under names that are only known at run time
local words = {"the","quick","brown","fox","jumps","over","lazy","dog"}
local function show(t) local k = {} for n in pairs(t) do k[#k+1] = tostring(n) end table.sort(k)
  for i = 1, #k do k[i] = k[i] .. "=" .. tostring(t[k[i]]) end print(table.concat(k, " ")) end
local function count(n) local c = {} for i = 1, n do local k = words[i % 8 + 1] c[k] = (c[k] or 0) + 1 end show(c) end
count(5) count(100) count(5000)
-- the same entry by a known name, before and after
local function known(k, n) local c = {x = 1, y = 2} local s = 0
  for i = 1, n do c[k] = c[k] + 1 s = s + c.x c.x = c.x + 2 s = s + c[k] end show(c) print(s) end
known("x", 3000) known("y", 3000) known("x", 10)
-- two names, perhaps the same one
local function two(a, b, n) local c = {p = 1, q = 10} local s = 0
  for i = 1, n do c[a] = c[a] + 1 c[b] = c[b] + 3 s = s + c[a] * 2 + c[b] end show(c) print(s) end
two("p", "q", 2000) two("p", "p", 2000) two("q", "p", 2000)
-- two tables, perhaps the same one
local function tabs(t, u, k, n) local s = 0 for i = 1, n do t[k] = t[k] + 1 u[k] = u[k] + 2 s = s + t[k] end show(t) print(s) end
local t, u = {a = 1, b = 2}, {a = 5, b = 6}
tabs(t, u, "a", 2000) tabs(t, t, "a", 2000) tabs(t, u, "b", 2000)
-- integer to fraction, to text, to nil, and a missing one
local function kinds(n) local c = {a = 0, b = 0.5, d = 1} local ks = {"a", "b", "d"} local s = 0
  for i = 1, n do local k = ks[i % 3 + 1] c[k] = c[k] + 1 if i == 1500 then c.a = c.a + 0.25 end s = s + c[k]
    if i == 2500 then c.d = "7" end end show(c) print(s) end
kinds(3000)
local function drop(n) local c = {} local e = 0 for i = 1, n do local k = words[i * 7 % 8 + 1] c[k] = (c[k] or 0) + 1 if c[k] == 50 then c[k] = nil e = e + 1 end end show(c) print(e) end
drop(5000)
-- with integer keys that make the table grow meanwhile
local function grow(n) local c = {x = 0, y = 0} local ks = {"x", "y"} for i = 1, n do local k = ks[i % 2 + 1] c[k] = c[k] + i c[i] = i * 2 end print(c.x, c.y, #c, c[n]) end
grow(3000)
local function apart(n) local c, d = {x = 0, y = 0}, {} local ks = {"x", "y"} for i = 1, n do local k = ks[i % 2 + 1] d[i] = i c[k] = c[k] + d[i] d[i] = c[k] end print(c.x, c.y, #d, d[n]) end
apart(3000)
-- made names, a metatable, a loop of inner tables
local function made(n) local c = {} for i = 1, n do local k = "k" .. i % 5 c[k] = (c[k] or 0) + i end show(c) end
made(3000)
local function meta(n) local log = 0 local c = setmetatable({}, {__index = function(_, k) return #k end, __newindex = function(t, k, v) log = log + 1 rawset(t, k, v) end})
  for i = 1, n do local k = words[i % 8 + 1] c[k] = c[k] + 1 end show(c) print(log) end
meta(3000)
local function inner(n) local g = {} for i = 1, 4 do g[i] = {hp = i, mp = 0} end local ks = {"hp", "mp"}
  for i = 1, n do local o, k = g[i % 4 + 1], ks[i % 3 % 2 + 1] o[k] = o[k] + 1 o.hp = o.hp + 1 end for i = 1, 4 do show(g[i]) end end
inner(4000)
local function hoisted(k, n) local c = {x = 1, y = 2} local s = 0 for i = 1, n do s = s + c[k] c.x = c.x + 1 end return s end
print(hoisted("x", 1000), hoisted("y", 1000), hoisted("x", 500))
