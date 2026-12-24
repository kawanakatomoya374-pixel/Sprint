-- methods, inherited values and missing arguments inside hot loops
local A = {} A.__index = A
function A.new(x) return setmetatable({x = x, v = 1}, A) end
function A:step(dt) self.x = self.x + self.v * dt end
function A:get() return self.x end
function A:opt(a, b, c) if a == nil then return 1 end return (b or 10) + (c or 100) end
local B = setmetatable({}, {__index = A}) B.__index = B
function B:both() return self:get() + 1 end
B.limit = 5
local list = {}
for i = 1, 200 do list[i] = A.new(i) end          -- integers at first, floats after the first round
for k = 1, 60 do for i = 1, #list do list[i]:step(0.5) end end
print(list[1].x, list[200].x)
local b, s, n = setmetatable({x = 3, v = 1}, B), 0, 0
for i = 1, 3000 do
  s = s + b:both()
  if b.limit == 5 and b.nothing == nil then n = n + 1 end
  if i == 1000 then b.x = 4 elseif i == 1500 then b.limit = 6 elseif i == 2000 then b.limit = nil
  elseif i == 2500 then B.get = function() return 100 end end
end
print(s, n)
s = 0
for i = 1, 3000 do s = s + b:opt() + b:opt(i) + b:opt(i, 2) + b:opt(i, nil, 3) end
print(s)
-- the metatable goes away, __index becomes a function
local o = setmetatable({}, {__index = {k = 2}})
s = 0
for i = 1, 2000 do
  s = s + (o.k or 0)
  if i == 1200 then getmetatable(o).__index = function(t, k) return #k * 10 end elseif i == 1800 then setmetatable(o, nil) end
end
print(s)
s = 0
for i = 1, 2000 do local t = {} t[1], t[2], t[3] = i, i, i if i % 2 == 0 then t[3] = nil end s = s + #t end
print(s, math.floor(7.5), #list)
