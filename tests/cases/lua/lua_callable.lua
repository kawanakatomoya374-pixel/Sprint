-- tables called like functions, and operators of metatables, in loops the compilers take
local function class(super)
  local c = {} c.__index = c
  return setmetatable(c, {__index = super, __call = function(k, ...)
    local o = setmetatable({}, k) if k.init then k.init(o, ...) end return o end})
end
local A = class() function A:init(x, y) self.x = x self.y = y or -1 end function A:sum() return self.x + self.y end
local B = class(A) function B:init(x, ...) A.init(self, x, ...) self.z = select("#", ...) end
local s = 0
for i = 1, 3000 do local a, b, c = A(i), B(i, 2), B(i, nil, 3) s = (s * 3 + a:sum() + b:sum() + b.z + c:sum() * c.z) % 1000003 end
print(s)
-- the __call changes on the way, or is a native function, or takes other numbers of arguments
local obj = setmetatable({n = 0}, {__call = function(self, a, b) self.n = self.n + (a or 0) return self.n + (b or 0) end})
s = 0
for i = 1, 2000 do
  if i == 1000 then getmetatable(obj).__call = function(self, a) return a * 2 end end
  if i == 1500 then getmetatable(obj).__call = function(self, ...) return select("#", ...) end end
  s = s + obj(i) + obj(i, i, i) + (i < 1000 and obj() or 0)
end
print(s, obj.n)
local cat = setmetatable({}, {__call = rawequal}) local k = 0 for i = 1, 300 do if cat(cat) then k = k + 1 end if not cat(i) then k = k + 1 end end print(k)
for i = 1, 200 do local ok, e = pcall(function() local t = setmetatable({}, {}) return t(i) end) if i == 200 then print(ok, (e:gsub("attempt to call.*", "call"))) end end
-- operators
local V = {} V.__index = V
local function vec(x, y) return setmetatable({x = x, y = y}, V) end
V.__add = function(a, b) return vec(a.x + b.x, a.y + b.y) end
V.__sub = function(a, b) if type(b) == "number" then return vec(a.x - b, a.y - b) end return vec(a.x - b.x, a.y - b.y) end
V.__mul = function(a, b) if type(a) == "number" then return vec(a * b.x, a * b.y) elseif type(b) == "number" then return vec(a.x * b, a.y * b) end return a.x * b.x + a.y * b.y end
V.__unm = function(a) return vec(-a.x, -a.y) end
V.__eq = function(a, b) return a.x == b.x and a.y == b.y end
V.__lt = function(a, b) return a.x < b.x or a.x == b.x and a.y < b.y end
V.__le = function(a, b) return a.x <= b.x and a.y <= b.y end
V.__div = function(a, k) return vec(a.x / k, a.y / k) end
V.__mod = function(a, k) return vec(a.x % k, a.y % k) end
local p, v, eq, lt, le, dot = vec(0, 0), vec(1, 0.5), 0, 0, 0, 0
for i = 1, 4000 do
  p = p + v * 0.5
  if p.x > 40 then v = -v p = p - 1 elseif p.x < -40 then v = -v end
  local q = vec(math.floor(p.x), math.floor(p.y))
  if p == q then eq = eq + 1 end if p ~= q then eq = eq + 2 end
  if p == p then eq = eq + 1 end
  if q < p then lt = lt + 1 end if p > q then lt = lt + 1 end if q <= p then le = le + 1 end
  dot = dot + (p * q) / 1000 + (2 * q % 7).x
end
print(p.x, p.y, eq, lt, le, string.format("%.9f", dot))
-- an __eq that gives no boolean, one that fails, two different ones, one that changes
local W = {__eq = function(a, b) return a.v == b.v and a.v or nil end}
local n = 0 local function w(i) return setmetatable({v = i}, W) end
for i = 1, 600 do if w(i % 3) == w(i % 2) then n = n + 1 end if i == 400 then W.__eq = function(a, b) return a.v ~= b.v end end end print(n)
local X, Y = {__eq = function() return true end}, {__eq = function() return true end}
n = 0 for i = 1, 300 do if setmetatable({}, X) == setmetatable({}, Y) then n = n + 1 end if setmetatable({}, X) == setmetatable({}, X) then n = n + 1000 end end print(n)
local Z = {__eq = function(a, b) if a.v > 90 then error("no " .. a.v, 0) end return a.v == b.v end}
n = 0 for i = 1, 100 do local ok, e = pcall(function() return setmetatable({v = i}, Z) == setmetatable({v = i - i % 2}, Z) end) n = n + (ok and (e and 1 or 0) or #e * 100) end print(n)
-- unary minus with one, two and many parameters; of a number, of a text
local U = {__unm = function(a, b) return rawequal(a, b) and a.k or -1 end} n = 0
for i = 1, 500 do local u = setmetatable({k = i}, U) n = n + -u - -i + -"2" end print(n)
