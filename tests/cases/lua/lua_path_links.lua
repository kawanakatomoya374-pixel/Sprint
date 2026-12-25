-- traces of one loop with many paths: links between them at the branch that went the other way; ipairs unrolled; aliasing tables
local function paths(n, seed)
  local a, b, c, d, e, x = 0, 0, 0, 0, 0, seed
  for i = 1, n do
    x = (x * 1103515245 + 12345) % 2147483648
    local r = math.floor(x/65536)
    if r % 2 == 0 then a = a + 1 else a = a + 3 end
    if r % 3 == 0 then b = b + i elseif r % 3 == 1 then b = b - 1 end
    if r % 5 < 2 then c = c + a % 7 else c = c - 1 end
    if r % 7 == 6 then d = d + 1; if i % 2 == 0 then e = e + d end end
  end
  return a, b, c, d, e
end
print(paths(20000, 1))
print(paths(20000, 77))
print(paths(3, 5))

local function pathstab(n)
  local o = {k = 0, m = 0, z = 0.5}
  local t = {}
  for i = 1, n do
    local v = (i * 7919) % 13
    if v < 4 then o.k = o.k + 1 else o.m = o.m + v end
    if v == 5 then t[#t + 1] = i end
    if v % 2 == 1 then o.z = o.z + 0.25 elseif v > 8 then o.k = o.k - 1 end
    if i % 997 == 0 then t = {} end
  end
  return o.k, o.m, o.z, #t, t[1]
end
print(pathstab(30000))

-- ipairs over short lists inside the traced loop
local function inv(n)
  local slots = {{id = 1, q = 0}, {id = 2, q = 0}, {id = 3, q = 0}}
  local other = {slots[2], slots[1], {id = 9, q = 0}}
  local miss, hit = 0, 0
  for i = 1, n do
    local want = i % 4 + 1
    local found
    for k, s in ipairs(slots) do
      if s.id == want then found = s; hit = hit + k; break end
    end
    if found then found.q = found.q + 1 else miss = miss + 1 end
    for _, s in ipairs(other) do s.q = s.q + s.id end
    if i == math.floor(n/2) then slots[4] = {id = 4, q = 100} end
    if i == math.floor(n/2) + 500 then slots[2] = nil end
    if i == math.floor(n/2) + 900 then slots[2] = slots[1]; slots.extra = 5 end
  end
  local sum = 0
  for _, s in ipairs(slots) do sum = sum + s.q end
  return miss, hit, sum, other[1].q, other[2].q, other[3].q
end
print(inv(4000))
print(inv(9001))

-- an empty list, a list with a hole, and one that is replaced
local function lists(n)
  local c, l = 0, {{}, {1, nil, 3}, {4, 5}, {6, x = 1}}
  for i = 1, n do
    for k, v in ipairs(l[i % 4 + 1]) do c = c + k * v end
    if i == n - 50 then l[1] = {10, 20} end
  end
  return c
end
print(lists(5000))

-- the error of a branch seldom taken names the right line, whatever trace was running
local function bad(n)
  local s = 0
  for i = 1, n do
    if i % 3 == 0 then s = s + 1 elseif i % 3 == 1 then s = s + 2 else s = s - 1 end
    if i == n then s = s + nil end
  end
end
print(pcall(bad, 3000))

-- another function or another class of object at the same place
local function kinds(n)
  local C1, C2, C3 = {}, {}, {}
  C1.__index = C1; C2.__index = C2; C3.__index = C3
  function C1:go(x) self.v = self.v + x return 1 end
  function C2:go(x) self.v = self.v - x return 2 end
  function C3:go(x) self.v = self.v * 0.5 + x return self.v end
  local fs = {function(a) return a end, function(a) return a * a end, function(a) return a - 1.5 end, math.abs, function(a) return -a end}
  local os = {}
  for i = 1, 60 do os[i] = setmetatable({v = i, f = fs[i % 5 + 1]}, i % 3 == 0 and C1 or i % 3 == 1 and C2 or C3) end
  local s, q = 0, 0
  for r = 1, n do
    for i = 1, #os do
      local o = os[i]
      s = s + o:go(i % 7)
      q = q + o.f(r % 11)
    end
    if r == n - 3 then setmetatable(os[5], C1); os[6].f = math.floor end
    if r == n - 2 then os[6].f = fs[1]; os[7].f = function(a) return a + 1000 end end
  end
  return s, q, os[1].v, os[2].v, os[3].v
end
print(kinds(300))
print(kinds(301))
