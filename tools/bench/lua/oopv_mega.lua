local C0 = {}; C0.__index = C0
function C0:step(x) return (self.a * 2 + x) % 1009 end
local C1 = {}; C1.__index = C1
function C1:step(x) return (self.a * 3 + x) % 1009 end
local C2 = {}; C2.__index = C2
function C2:step(x) return (self.a * 4 + x) % 1009 end
local C3 = {}; C3.__index = C3
function C3:step(x) return (self.a * 5 + x) % 1009 end
local C4 = {}; C4.__index = C4
function C4:step(x) return (self.a * 6 + x) % 1009 end
local C5 = {}; C5.__index = C5
function C5:step(x) return (self.a * 7 + x) % 1009 end
local C6 = {}; C6.__index = C6
function C6:step(x) return (self.a * 8 + x) % 1009 end
local C7 = {}; C7.__index = C7
function C7:step(x) return (self.a * 9 + x) % 1009 end
local objs = {}
for i = 0, 3999 do
  local k = i % 8
  if k == 0 then objs[#objs+1] = setmetatable({a = i % 17}, C0)
  elseif k == 1 then objs[#objs+1] = setmetatable({a = i % 17}, C1)
  elseif k == 2 then objs[#objs+1] = setmetatable({a = i % 17}, C2)
  elseif k == 3 then objs[#objs+1] = setmetatable({a = i % 17}, C3)
  elseif k == 4 then objs[#objs+1] = setmetatable({a = i % 17}, C4)
  elseif k == 5 then objs[#objs+1] = setmetatable({a = i % 17}, C5)
  elseif k == 6 then objs[#objs+1] = setmetatable({a = i % 17}, C6)
  elseif k == 7 then objs[#objs+1] = setmetatable({a = i % 17}, C7)
  end
end
local s = 0
for r = 0, 799 do
  for i = 1, #objs do s = (s + objs[i]:step(r)) % 1000003 end
end
print(s)
