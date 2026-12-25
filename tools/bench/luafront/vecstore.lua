local V={} V.__index=V local function new(x,y) return setmetatable({x=x,y=y},V) end V.__add=function(a,b) return new(a.x+b.x,a.y+b.y) end V.__mul=function(a,k) return new(a.x*k,a.y*k) end
local ps,vs={}, {} for i=1,1000 do ps[i]=new(i,i) vs[i]=new(1,0.5) end for r=1,1000 do for i=1,1000 do ps[i]=ps[i]+vs[i]*0.01 end end print(ps[1].x,ps[1000].y)
