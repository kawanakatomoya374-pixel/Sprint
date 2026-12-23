local P={} P.__index=P
function P:step() self.x=self.x+self.v if self.x>1000 or self.x<0 then self.v=-self.v end end
local ps={}
for i=0,999 do ps[i+1]=setmetatable({x=i%1000,v=i%7+1},P) end
for r=1,1000 do for i=1,#ps do ps[i]:step() end end
local s=0 for i=1,#ps do s=s+ps[i].x end
print(s)
