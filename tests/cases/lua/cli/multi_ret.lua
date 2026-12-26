-- several results of a function, taken by the caller in every way there is
local function two(a, b) return a, b end
local function three(a) return a, a + 1, {a + 2} end
local function four(a) return a, nil, a * 2, "s" .. a end
local function five(a) return a, a + 1, a + 2, a + 3, a + 4 end
local function none() return end
local function nilfirst(a) return nil, a end
local function tail(a) return three(a) end
local function tail2(a, n) if n > 0 then return tail(a) end return tail(a + 1) end
local function count(n, a, b) if n == 0 then return b, a end return count(n - 1, b, a) end
local function maybe(i) if i % 3 == 0 then return i, "x" elseif i % 3 == 1 then return i end return nil, "e" .. i end
gx, gy, gz = 0, 0, 0
local out = {}
local function put(...) local l = {...} for i = 1, select("#", ...) do l[i] = tostring(l[i]) end out[#out + 1] = table.concat(l, ",") end
local T = tostring

local function mix(n)
  local s = 0
  for i = 1, n do
    local a, b = two(i, i + 1)
    local c, d, e = three(i)
    local f, g, h, k, l = four(i)
    local m, o = five(i)
    local p, q = none()
    local r, t = nilfirst(i)
    local u, v, w = tail(i)
    local x, y, z = tail2(i, i % 2)
    local aa, bb = count(i % 5, i, "c")
    local cc, dd = maybe(i)
    local one = two(i, 5) + three(i)
    local par = (four(i))
    two(i, i)
    tail(i)
    gx, gy, gz = tail(i)
    a, b = b, a
    a, b = two(b, a)
    s = s + a * 2 + b + c + d + e[1] + f + h + #k + m + o + u + v + w[1] + x + y + z[1] + one + par + gx + gy + gz[1]
    if p ~= nil or q ~= nil or r ~= nil or t ~= i or g ~= nil or l ~= nil then error("wrong") end
    if i % 97 == 0 then put(i, T(aa), T(bb), T(cc), T(dd), s) end
  end
  return s, n
end
put(mix(400)); put(mix(3)); put((mix(200)))

-- the same variable twice, captured variables, fields, a list of results in the middle
local function capt(n)
  local fs = {}
  for i = 1, n do
    local a, b = two(i, i * 2)
    fs[i] = function() a = a + 1; return a, b end
  end
  local s = 0
  for i = 1, n do local a, b = fs[i](); local c = fs[i](); s = s + a * b + c end
  return s
end
put(capt(150))
local obj = {}
function obj:m(i) self.n = i; return self, i, i + 1 end
local function fields(n)
  local t = {}
  for i = 1, n do
    t.a, t.b = two(i, i + 1)
    t[i], t[i + 1] = tail(i)
    local o, j, k = obj:m(i)
    if o ~= obj or j ~= i or k ~= i + 1 then error("m") end
    local l = {two(i, 1), two(i, 2)}
    if #l ~= 3 or select("#", five(i)) ~= 5 then error("l") end
  end
  return t.a, t.b, #t, obj.n
end
put(fields(200))

-- through pcall, error, metamethods, iterators and coroutines
local function risky(i) if i % 7 == 0 then error({i}) end return i, i + 1 end
local mt = setmetatable({}, {__index = function(_, k) return k, 99 end, __call = function(_, a) return a, a * 3 end, __add = function(a, b) return 7, 8 end})
local function iter(n, i) if i < n then return i + 1, i * i end end
local function range(n) return iter, n, 0 end
local function paths(n)
  local s = 0
  for i = 1, n do
    local ok, a, b = pcall(risky, i)
    if ok then s = s + a + b else s = s - a[1] end
    local c, d = mt(i)
    local e, f = mt[i]
    local g, h = mt + 1
    if f ~= nil or h ~= nil or g ~= 7 then error("mt") end
    s = s + c + d + e
    for k, v in range(5) do s = s + k * v end
    local ok2, x, y = pcall(function() local p, q = tail(i); return q, p end)
    if not ok2 then error("pcall") end
    s = s + x - y
  end
  return s, "p"
end
put(paths(300))
local co = coroutine.wrap(function(a, b)
  for i = 1, 200 do
    local x, y = two(a, b)
    a, b = coroutine.yield(y, x)
    local p, q = (function() return coroutine.yield(i, -i) end)()
    a, b = a + p, b + q
  end
  return "end", "of"
end)
local function drive()
  local s, a, b = 0, 1, 2
  for i = 1, 200 do
    a, b = co(a, b)
    s = s + a - b
    local c, d = co(a % 10, b % 10)
    s = s + c * d
    a, b = 1, i
  end
  return s
end
put(pcall(drive)); put(co(1, 2)); put(pcall(co))
local c2 = coroutine.create(function(...) local a, b = two(...); return tail(a) end)
local ok, r1, r2, r3 = coroutine.resume(c2, 5, 6)
put(T(ok), r1, r2, r3[1])

-- garbage on the way, deep recursion
local function strs(i) return "a" .. i, "b" .. i, {i}, "d" .. i end
local function gc(n) local l = 0; for i = 1, n do local a, b, c, d = strs(i); local e = {a, b}; l = l + #a + #b + c[1] + #d + #e end return l end
put(gc(3000))
local function tree(d) if d == 0 then return 1, 0 end local a, b = tree(d - 1); local c, e = tree(d - 1); return a + c, b + e + 1 end
put(tree(12))
local function deep(n) if n == 0 then return 0, 1 end local a, b = deep(n - 1); return b, a + 1 end
put(deep(150))

-- functions of the libraries
local function lib(n)
  local s, t = 0, {3, 4, 5, 6, 7}
  for i = 1, n do
    local str = "k" .. i % 13 .. " = v" .. i
    local a, b = string.find(str, "=", 1, true)
    local c, d, e = str:find("(%d+)", 2)
    local k, v = str:match("(%w+) = (%w+)")
    local g, m = str:gsub("%d", "#")
    local one = str:gsub("k", "")
    local h, j = str:gsub("%a", function(x) local p, q = two(x, x) return p .. q end)
    local w, x, y = str:byte(1, 3)
    local z = str:byte(2, 2)
    local f, r = math.modf(i * 0.25)
    local fr, ex = math.frexp(i)
    local u1, u2, u3 = unpack(t)
    local u4, u5 = unpack(t, 5)
    local n1, n2 = next(t, i % 5 + 1)
    local n3 = next(t)
    local no, no2 = str:find("zz")
    local no3, no4 = str:match("(z)(z)")
    if no ~= nil or no2 ~= nil or no3 ~= nil or no4 ~= nil or u5 ~= nil or c ~= 2 or #e ~= d - 1 then error("lib") end
    s = s + a + b + d + #k + #v + #g + m + #one + #h + j + w + x + y + z + f + r * 4 + fr * 1024 + ex + u1 + u2 + u3 + u4 + (n1 or 50) + (n2 or 60) + n3
  end
  return s, select("#", ("abc"):byte(1, 3))
end
put(lib(400))
put(pcall(string.gsub, "x", "("))
local function badgsub() local a, b = ("abc"):gsub("b", function() error("no", 0) end) return a, b end
put(pcall(badgsub)) put(pcall(badgsub))
print(table.concat(out, "\n"))
