local V={}
V.__add=function(a,b) return setmetatable({x=a.x+b.x,y=a.y+b.y},V) end
local function new(x,y) return setmetatable({x=x,y=y},V) end
local acc,d=new(0,0),new(1,2)
for i=0,999999 do acc=acc+d end
print(acc.x,acc.y)
