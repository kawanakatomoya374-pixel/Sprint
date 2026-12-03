local Base = {}; Base.__index = Base
function Base.new(v) return setmetatable({v = v}, Base) end
function Base:val() return self.v end
local Mid = setmetatable({}, {__index = Base}); Mid.__index = Mid
function Mid:val() return Base.val(self) + 1 end
local Leaf = setmetatable({}, {__index = Mid}); Leaf.__index = Leaf
function Leaf:val() return Mid.val(self) * 2 % 1000003 end
local o = setmetatable({v = 5}, Leaf)
local s = 0
for i = 0, 2999999 do
  o.v = i % 100
  s = (s + o:val()) % 1000003
end
print(s)
