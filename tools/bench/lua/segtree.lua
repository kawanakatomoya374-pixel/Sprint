local floor = math.floor
local Seg = {}
Seg.__index = Seg
function Seg.new(n)
  local t = {}
  for i = 0, 2 * n - 1 do t[i] = 0 end
  return setmetatable({n = n, t = t}, Seg)
end
function Seg:update(i, v)
  i = i + self.n
  self.t[i] = v
  while i > 1 do
    i = floor(i / 2)
    self.t[i] = self.t[2 * i] + self.t[2 * i + 1]
  end
end
function Seg:sum(l, r)
  local s = 0
  l = l + self.n
  r = r + self.n
  while l < r do
    if l % 2 == 1 then s = s + self.t[l]; l = l + 1 end
    if r % 2 == 1 then r = r - 1; s = s + self.t[r] end
    l = floor(l / 2)
    r = floor(r / 2)
  end
  return s
end
local st, s = Seg.new(4096), 0
for i = 0, 399999 do
  st:update((i * 7919) % 4096, i % 1000)
  local a, b = (i * 31) % 4096, (i * 17) % 4096
  if a < b then s = s + st:sum(a, b) else s = s + st:sum(b, a) end
end
print(string.format("%.0f", s))
