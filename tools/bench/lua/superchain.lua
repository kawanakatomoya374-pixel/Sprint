local A = {} A.__index = A
function A.new(v) return setmetatable({v = v}, A) end
function A:score(k) return self.v + k end
local B = setmetatable({}, A) B.__index = B
function B:score(k) return A.score(self, k) * 2 % 1009 end
local C = setmetatable({}, B) C.__index = C
function C:score(k) return B.score(self, k) + 1 end
local function run()
  local objs = {}
  for i = 0, 9 do objs[i + 1] = setmetatable({v = i}, C) end
  local s = 0
  for r = 0, 599999 do
    for i = 1, 10 do s = s + objs[i]:score(r) end
  end
  print(s)
end
run()
