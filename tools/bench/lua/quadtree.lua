local Quad = {}
Quad.__index = Quad
local function new(x, y, w) return setmetatable({x = x, y = y, w = w, pts = {}, kids = nil}, Quad) end
function Quad:insert(px, py)
  if self.kids then
    local k = (px >= self.x + self.w / 2 and 1 or 0) + (py >= self.y + self.w / 2 and 2 or 0)
    self.kids[k + 1]:insert(px, py)
    return
  end
  local pts = self.pts
  pts[#pts + 1] = {px, py}
  if #pts > 8 and self.w > 1 then
    local h = self.w / 2
    self.kids = {new(self.x, self.y, h), new(self.x + h, self.y, h), new(self.x, self.y + h, h), new(self.x + h, self.y + h, h)}
    self.pts = {}
    for i = 1, #pts do self:insert(pts[i][1], pts[i][2]) end
  end
end
function Quad:count(x0, y0, x1, y1)
  if x1 < self.x or y1 < self.y or x0 >= self.x + self.w or y0 >= self.y + self.w then return 0 end
  local n, pts = 0, self.pts
  for i = 1, #pts do
    local p = pts[i]
    if p[1] >= x0 and p[1] <= x1 and p[2] >= y0 and p[2] <= y1 then n = n + 1 end
  end
  if self.kids then for i = 1, 4 do n = n + self.kids[i]:count(x0, y0, x1, y1) end end
  return n
end
local s = 0
for r = 0, 7 do
  local q = new(0, 0, 1024)
  for i = 0, 3999 do q:insert((i * 7919 + r) % 1021, (i * 6007) % 1019) end
  for i = 0, 1499 do local x, y = (i * 31) % 900, (i * 57) % 900; s = s + q:count(x, y, x + 100, y + 100) end
end
print(s)
