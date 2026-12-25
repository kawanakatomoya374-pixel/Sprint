-- leaving a loop by `break`; lists next to fields; methods found through metatables, __newindex with and without the key
local floor = math.floor
local H = {} H.__index = H
function H.new() return setmetatable({n = 0}, H) end
function H:push(v)
  local n = self.n + 1 self.n = n local i = n
  while i > 1 do local p = floor(i / 2) if self[p] <= v then break end self[i] = self[p] i = p end
  self[i] = v
end
function H:pop()
  local r, n = self[1], self.n local v = self[n] self[n] = nil n = n - 1 self.n = n
  if n == 0 then return r end
  local i = 1
  while true do
    local c = i * 2 if c > n then break end
    if c < n and self[c + 1] < self[c] then c = c + 1 end
    if self[c] >= v then break end
    self[i] = self[c] i = c
  end
  self[i] = v return r
end
local h, x, s = H.new(), 42, 0
for i = 1, 3000 do x = (x * 1103515245 + 12345) % 2147483648 h:push(i % 3 == 0 and x / 7 or x) end
local last = -1
for i = 1, 3000 do local v = h:pop() assert(v >= last) last = v s = (s * 31 + floor(v)) % 1000003 end
print(s, h.n, #h)

-- values that live on after the break
local function find(t, want)
  local at, seen = 0, 0
  local prev
  for i = 1, #t do
    local v = t[i]
    if v == want then at = i break end
    if v > want * 3 then break end
    prev = v
    seen = seen + 1
  end
  return at, seen, prev
end
local t = {tag = "x"}
for i = 1, 400 do t[i] = (i * 37) % 401 end
for _, w in ipairs{5, 100, 399, 400, 1000, 7} do print(find(t, w)) end
local function lastx(n)
  local x, i = nil, 0
  while true do i = i + 1 x = i * 3 if x % 7 == 0 and i > n then break end end
  return x, i
end
for k = 1, 40 do lastx(k * 5) end
print(lastx(0), lastx(100), lastx(1000))
local function skip(n)
  local c, i = 0, 0
  while true do i = i + 1 if i > n then break end if i % 5 ~= 0 then c = c + i end end
  return c, i
end
print(skip(5), skip(5000))
local function mark(q, n)
  local hits = 0
  for r = 1, n do
    for i = 1, #q do
      if q[i] == r then q[i] = r + #q hits = hits + 1 break end
      if q[i] > 100000 then break end
    end
  end
  return hits, q[1], q[#q]
end
print(mark({count = 1, 3, 1, 2, 5}, 500))

-- lists next to fields: holes, other kinds of values, a key that is a float, growth
local function mixed(n)
  local a = {name = "a", size = 0}
  for i = 1, n do a[i] = i a.size = a.size + 1 end
  local s = 0
  for r = 1, 50 do for i = 1, n do s = s + a[i] a[i] = a[i] + 1 end end
  for i = 1, n do if i % 10 == 0 then a[i] = i + 0.5 end end
  for r = 1, 50 do for i = 1, n do s = s + a[i] end end
  a[n] = nil a[5] = nil a[n + 1] = 7
  for i = 1, n do s = s + (a[i] or 1000) end
  a[3.0] = -1
  return s, a[3], a.size, a[n + 1]
end
print(mixed(60)) print(mixed(300))

-- methods up a chain, a function as __index, a method that appears later, __newindex
local A, B = {}, {} A.__index = A B.__index = B setmetatable(B, A)
function A:base(x) return x + self.k end
function B:own(x) return x * 2 end
local log = {}
local C = {__index = function(o, k) return k == "dyn" and function(self, x) return -x end or nil end, __newindex = function(o, k, v) rawset(o, k, v) log[#log + 1] = k end}
local o, c = setmetatable({k = 3}, B), setmetatable({k = 1}, C)
local sum = 0
for i = 1, 5000 do
  sum = sum + o:base(i) + o:own(i) + c:dyn(i)
  c.k = i
  if i == 4000 then function o:own(x) return x end end
  if i == 4500 then o.own = nil function B:base(x) return 1 end end
  if i % 1000 == 0 then c["n" .. i] = i end
end
print(sum, c.k, #log, log[1], log[5])
print(floor(-2.5), floor(2^40 + 0.5), floor(-0.25), floor(7), floor(2^60))
print(pcall(function() for i = 1, 200 do local q = i < 150 and 1.5 or {} floor(q) end end))
