local Sq = {} Sq.__index = Sq function Sq:area() return self.s * self.s end
local Rc = {} Rc.__index = Rc function Rc:area() return self.w * self.h end
local Tr = {} Tr.__index = Tr function Tr:area() return math.floor(self.b * self.h / 2) end
local function run()
  local shapes = {}
  for i = 0, 299 do
    local k, o = i % 3
    if k == 0 then o = setmetatable({s = i % 10}, Sq) elseif k == 1 then o = setmetatable({w = i % 7, h = i % 11}, Rc) else o = setmetatable({b = i % 13, h = i % 5}, Tr) end
    shapes[#shapes + 1] = o
  end
  local s = 0
  for r = 1, 3000 do for i = 1, #shapes do s = s + shapes[i]:area() end end
  print(s)
end
run()
