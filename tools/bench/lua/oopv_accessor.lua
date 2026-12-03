local Acc = {}; Acc.__index = Acc
function Acc:get_x() return self.x end
function Acc:set_x(v) self.x = v end
function Acc:get_y() return self.y end
function Acc:add_y(d) self.y = self.y + d end
local a = setmetatable({x = 1, y = 2}, Acc)
local s = 0
for i = 0, 3999999 do
  a:set_x(a:get_x() + 1)
  a:add_y(a:get_x() % 3)
  s = (s + a:get_y()) % 1000003
end
print(s)
