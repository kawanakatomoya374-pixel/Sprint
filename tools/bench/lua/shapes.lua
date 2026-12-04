local Sq={} Sq.__index=Sq
local Rect={} Rect.__index=Rect
function Sq:area() return self.s*self.s end
function Rect:area() return self.w*self.h end
local xs={}
for i=0,999 do
  if i%2==0 then xs[#xs+1]=setmetatable({s=i%17+1},Sq)
  else xs[#xs+1]=setmetatable({w=i%13+1,h=i%7+1},Rect) end
end
local s=0
for r=1,3000 do for i=1,#xs do s=s+xs[i]:area() end end
print(s)
