local B = {}; B.__index = B
function B.new() return setmetatable({v = 1}, B) end
function B:add(k) self.v = self.v + k; return self end
function B:mul(k) self.v = self.v * k % 1000003; return self end
function B:get() return self.v end
local s = 0
for i = 0, 1499999 do
  local b = B.new()
  s = (s + b:add(i):mul(3):add(7):mul(5):get()) % 1000003
end
print(s)
