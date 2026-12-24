local Rect = {}
Rect.__index = Rect
local function new(x, y, w, h) return setmetatable({x = x, y = y, w = w, h = h}, Rect) end
function Rect:moved(dx, dy) return new(self.x + dx, self.y + dy, self.w, self.h) end
function Rect:hits(o) return self.x < o.x + o.w and o.x < self.x + self.w and self.y < o.y + o.h and o.y < self.y + self.h end
local walls, me, hits = {}, new(0, 0, 4, 4), 0
for i = 0, 29 do walls[i + 1] = new(i * 13 % 100, i * 29 % 100, 5, 7) end
for i = 0, 1999999 do
  local n, ok = me:moved((i * 7) % 5 - 2, (i * 11) % 5 - 1), true
  for k = 1, #walls do if n:hits(walls[k]) then ok = false; hits = hits + 1; break end end
  if ok then me = n end
  if me.x > 100 or me.y > 100 or me.x < 0 or me.y < 0 then me = new((i * 3) % 100, (i * 5) % 100, 4, 4) end
end
print(hits, me.x, me.y)
