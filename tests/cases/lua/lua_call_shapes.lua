-- calls whose argument count, callee or argument list varies, table fields named by a variable, and numbers that turn into fractions, in hot loops
local function rest(a, ...) local t = {...} return a + #t + (t[1] or 0.5) end
local function sum(a, b, c) return a + (b or 1) + (c or 2) end
local function pair(t) return t.x, t.y end
local function many(...) return ... end
local F = {function(a) return a + 1 end, function(a, b) return a - (b or 2) end, function(a, ...) return a + select("#", ...) end, sum, rest, function() return 4 end}
local function app(f, ...) return f(...) end
local p = {x = 3, y = 0.5}

local r = {}
for k = 1, 9 do r[k] = 0 end
for i = 1, 3000 do
  r[1] = r[1] + F[i % 6 + 1](i, 2, 3, 4)
  r[2] = r[2] + F[i % 6 + 1](i)
  r[3] = r[3] + app(F[i % 6 + 1], i, pair(p))
  r[4] = r[4] + rest(i, many()) + rest(i, many(7)) + rest(i, pair(p))
  r[5] = r[5] + sum(pair(p)) + sum(many(1, 2, 3, 4)) + sum(1, many())
  r[6] = r[6] + math.max(i % 7, pair(p)) - math.min(1, pair(p))
  r[7] = bit.bxor(r[7], many(i, 5, 9))
  r[8] = r[8] + select("#", many(nil, nil)) + select(2, 9, i)
  r[9] = r[9] + #string.format("%d %s", many(i, "ab"))
end
print(table.concat(r, " "))

-- t[name]: there, not there, written under its other name, removed
local names, t = {"a", "b", "c", "d"}, {a = 1, b = 2.5, c = 3}
local s, miss = 0, 0
for i = 1, 4000 do
  local k = names[i % 4 + 1]
  local v = t[k]
  if v then s = s + v else miss = miss + 1 end
  if i % 4 == 0 then t[k] = i % 9 s = s + t.a t.a = 2 s = s + t[k] end
  if i % 1000 == 0 then t.d = i t.b = nil elseif i % 1000 == 7 then t.d = nil t.b = i end
end
print(s, miss, t.a, t.b, t.c, t.d)
local index = setmetatable({}, {__index = function(_, k) return #k end})
local q = 0
for i = 1, 2000 do q = q + index[names[i % 4 + 1]] end
print(q)

-- loops over pairs and ipairs, entered often
local n, list = 0, {5, 6, 7, x = 1}
for i = 1, 2000 do
  for k, v in ipairs(list) do n = n + k * v end
  for _, v in pairs(list) do n = n + v end
  if i == 1000 then list = {1, 2, nil, 4} elseif i == 1500 then list = setmetatable({}, {__index = function(_, k) if k < 4 then return k end end}) end
end
print(n)

-- a zero that becomes a fraction, a field and an element that do
local z, o, e = 0, {v = 0}, {0, 0}
for i = 1, 3000 do z = z + i / 4 o.v = o.v * 0.5 + i e[i % 2 + 1] = e[i % 2 + 1] + 0.25 end
print(z, o.v, e[1], e[2], ({0, 1 / 2})[1], tostring(o.w or 0))
print(#e, e[1.0] == e[1], ("%d"):format(e[1]), 10 .. "", 7 % 3 .. "")

-- errors keep their place
print(pcall(function() local u = {} for i = 1, 200 do u = i < 150 and u or nil local _ = u[names[1]] end end))
print(pcall(function() for i = 1, 200 do F[i < 150 and 1 or 9](i, i) end end))
print(pcall(function() for i = 1, 200 do sum(i < 150 and 1 or {}) end end))
