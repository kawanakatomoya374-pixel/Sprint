-- linked objects: references stored into fields while more values are live than there are registers; comparisons kept as values
local L = {} L.__index = L
function L.new(n) local h, t = {}, {} h.next = t t.prev = h return setmetatable({n = 0, cap = n, map = {}, head = h, tail = t}, L) end
function L:unlink(e) e.prev.next = e.next e.next.prev = e.prev end
function L:front(e) local h = self.head e.next = h.next e.prev = h h.next.prev = e h.next = e end
function L:get(k) local e = self.map[k] if e then self:unlink(e) self:front(e) return e.v end end
function L:put(k, v)
  local e = self.map[k]
  if e then e.v = v self:unlink(e) self:front(e) return end
  if self.n >= self.cap then local o = self.tail.prev self:unlink(o) self.map[o.k] = nil self.n = self.n - 1 end
  e = {k = k, v = v} self.map[k] = e self:front(e) self.n = self.n + 1
end
local c, x, hit = L.new(50), 1, 0
for i = 1, 20000 do
  x = (x * 1103515245 + 12345) % 2147483648
  local k = math.floor(x / 65536) % 80
  if c:get(k) then hit = hit + 1 else c:put(k, i) end
end
local n, sum, e = 0, 0, c.head.next
while e ~= c.tail do n = n + 1 sum = sum + e.k * n e = e.next assert(e.prev.next == e) end
print(hit, c.n, n, sum)

-- the same comparisons between an integer and a float, as values
local function quad(px, py, x, y, w) local h = w / 2 return (px >= x + h and 1 or 0) + (py >= y + h and 2 or 0) + 1 end
local cnt = {0, 0, 0, 0}
for i = 1, 3000 do local q = quad(i % 64, i * 7 % 64, 0.0, 0.5, 64.0) cnt[q] = cnt[q] + 1 end
print(cnt[1], cnt[2], cnt[3], cnt[4])
local nan, big = 0 / 0, 2 ^ 53
local function cmp(a, b) return a < b, a <= b, a > b, a >= b end
for i = 1, 100 do cmp(i, i + .5) end
print(cmp(1, nan)) print(cmp(nan, 1)) print(cmp(3, 3.0)) print(cmp(big, big + 2)) print(cmp("a", "b"))
print(pcall(cmp, 1, "x"))

-- equality of strings and tables that differ
local function same(a, b) return a == b end
local s1, s2, s3 = ("x"):rep(50), ("x"):rep(50), ("x"):rep(49) .. "y"
local t1, t2 = {}, {}
local mt = {__eq = function(a, b) return a.id == b.id end}
local m1, m2, m3 = setmetatable({id = 1}, mt), setmetatable({id = 1}, mt), setmetatable({id = 2}, mt)
local r = 0
for i = 1, 200 do
  if same(s1, s2) then r = r + 1 end if same(s1, s3) then r = r + 1000 end if same("abc", "abd") then r = r + 1000 end if same("", "") then r = r + 1 end
  if same(t1, t2) then r = r + 1000 end if same(t1, t1) then r = r + 1 end if same(m1, m2) then r = r + 1 end if same(m1, m3) then r = r + 1000 end if same(m1, t1) then r = r + 1000 end
end
print(r)

-- packing arguments, hexadecimal both ways
local function pack2(...) local a = {...} a[#a + 1] = 9 return #a, a[1], a[#a] end
for i = 1, 100 do pack2(i, 2, 3) end
print(pack2()) print(pack2(1)) print(pack2(1, 2, 3, 4)) print(pack2(1, 2, 3, 4, 5, 6, 7, 8, 9, 10))
local function keys(...) local a = 0 for k, v in pairs {...} do a = a + k end return a end
print(keys(1, nil, 3), keys(1, 2, 3, 4, 5, 6, 7, 8, 9), keys())
for _, f in ipairs {"%x", "%X", "%5x", "%-5X|", "%05x", "%#x", "%.3x"} do for _, v in ipairs {0, 1, 255, 48879, -1, 2 ^ 40, 3.0} do io.write(string.format(f, v), " ") end print() end
for _, v in ipairs {"ff", "FF", "0x10", " a ", "g", "", "-f", "1fffffffffffff", "fffffffffffff"} do io.write(tostring(tonumber(v, 16)), " ") end print()

-- small lists made in a loop: read, written, longer, kept, nested; #t after t[#t + 1] = v
local q, d, sum2 = {{1, 1}}, {}, 0
for i = 1, 60 do d[i] = {} end
for i = 1, 3000 do
  local x, y = i % 60 + 1, i * 7 % 50 + 1
  local p = {x, y}
  p[1] = p[1] + 1 p[3] = i
  sum2 = (sum2 + p[1] * p[2] + #p + p[3]) % 1000003
  if not d[x][y] then d[x][y] = i q[#q + 1] = {x, y} q[#q + 1] = {i, {x, "s"}, y = nil} end
  sum2 = sum2 + #q
  local o = q[i % #q + 1]
  sum2 = sum2 + o[1] + #o
end
print(sum2, #q, q[2][1], q[2][2], q[3][2][2], #q[3])
local parts, last = {}, {0, 0}
for i = 1, 500 do parts[#parts + 1] = i parts[#parts + 1] = "," local prev = last last = {i, prev[1]} end
print(#parts, #table.concat(parts), last[1], last[2])
local other = parts
for i = 1, 300 do parts[#parts + 1] = "x" other[#other + 1] = "y" sum2 = sum2 + #parts + #other end
print(#parts, sum2)
