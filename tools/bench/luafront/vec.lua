local V={} V.__index=V local function new(x,y) return setmetatable({x=x,y=y},V) end V.__add=function(a,b) return new(a.x+b.x,a.y+b.y) end V.__mul=function(a,k) return new(a.x*k,a.y*k) end
local p,v=new(0,0),new(1,0.5) for i=1,5e6 do p=p+v*0.01 end print(p.x,p.y)
