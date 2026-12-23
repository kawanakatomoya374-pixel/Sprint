local Vec = {} Vec.__index = Vec
local function new(x, y) return setmetatable({x = x, y = y}, Vec) end
function Vec:add(o) return new(self.x + o.x, self.y + o.y) end
function Vec:len() return math.sqrt(self.x * self.x + self.y * self.y) end
local function run()
  local s = 0.0
  for i = 0, 599999 do
    local v = new(i % 10 * 1.0, 1.0):add(new(2.0, i % 7 * 1.0))
    s = s + v:len()
  end
  print(s)
end
run()
