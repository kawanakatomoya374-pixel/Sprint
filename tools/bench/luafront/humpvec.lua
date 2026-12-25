local vector={} vector.__index=vector
local function new(x,y) return setmetatable({x=x or 0,y=y or 0},vector) end
function vector.__add(a,b) return new(a.x+b.x,a.y+b.y) end function vector.__sub(a,b) return new(a.x-b.x,a.y-b.y) end
function vector.__mul(a,b) if type(a)=="number" then return new(a*b.x,a*b.y) elseif type(b)=="number" then return new(b*a.x,b*a.y) else return a.x*b.x+a.y*b.y end end
function vector:len2() return self.x*self.x+self.y*self.y end function vector:len() return math.sqrt(self:len2()) end
function vector:normalized() local l=self:len() if l>0 then return new(self.x/l,self.y/l) end return new(0,0) end
function vector:rotated(phi) local c,s=math.cos(phi),math.sin(phi) return new(c*self.x-s*self.y,s*self.x+c*self.y) end
local p,v=new(1,2),new(3,4) for i=1,300000 do v=v:rotated(0.01) p=p+v:normalized()*0.5 if p:len()>100 then p=p-v*2 end end print(string.format("%.6f %.6f",p.x,p.y))
