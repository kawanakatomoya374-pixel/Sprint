local Vec = {}; Vec.__index = Vec
local function new(x, y) return setmetatable({x = x, y = y}, Vec) end
function Vec:dot(o) return self.x * o.x + self.y * o.y end
function Vec:add(o) return new(self.x + o.x, self.y + o.y) end
local w = new(3, 4)
local s = 0
for i = 0, 2999999 do
  local v = new(i % 100, i % 7)
  local u = v:add(w)
  s = (s + u:dot(w)) % 1000003
end
print(s)
