local function class(base) local c = {}; c.__index = c; c.base = base; return setmetatable(c, base) end
local Shape = class(); Shape.n = 0
local Circle, Square, Tri = class(Shape), class(Shape), class(Shape)
Circle.r = 2; Square.w = 3; Tri.b = 4
local function is(x, c)
  local k = getmetatable(x)
  while k do if k == c then return true end; k = k.base end
  return false
end
local xs = {setmetatable({r = 2}, Circle), setmetatable({w = 3}, Square), setmetatable({b = 4}, Tri), setmetatable({}, Shape), setmetatable({w = 3}, Square)}
local s = 0
for i = 0, 2999999 do
  local x = xs[i % 5 + 1]
  if is(x, Circle) then s = s + x.r
  elseif is(x, Square) then s = s + x.w
  elseif is(x, Tri) then s = s + x.b
  elseif is(x, Shape) then s = s + 1 end
end
print(s)
