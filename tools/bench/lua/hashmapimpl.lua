local Map = {}
Map.__index = Map
local band = bit.band
local function new(cap)
  local keys, vals = {}, {}
  for i = 0, cap - 1 do keys[i] = -1; vals[i] = 0 end
  return setmetatable({keys = keys, vals = vals, mask = cap - 1, n = 0}, Map)
end
function Map:slot(k)
  local i = (k * 40503) % 65536
  while self.keys[i] ~= -1 and self.keys[i] ~= k do i = band(i + 1, self.mask) end
  return i
end
function Map:put(k, v)
  local i = self:slot(k)
  if self.keys[i] == -1 then self.keys[i] = k; self.n = self.n + 1 end
  self.vals[i] = v
end
function Map:get(k) return self.vals[self:slot(k)] end
local m, s = new(65536), 0
for r = 0, 79 do
  for i = 0, 29999 do m:put(i * 3, i + r) end
  for i = 0, 29999 do s = s + m:get(i * 3) end
end
print(s, m.n)
