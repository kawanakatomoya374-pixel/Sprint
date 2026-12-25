local Object={} Object.__index=Object
function Object:new() end
function Object:extend() local cls={} for k,v in pairs(self) do if k:find("__")==1 then cls[k]=v end end cls.__index=cls cls.super=self setmetatable(cls,self) return cls end
function Object:is(T) local mt=getmetatable(self) while mt do if mt==T then return true end mt=getmetatable(mt) end return false end
function Object:__call(...) local obj=setmetatable({},self) obj:new(...) return obj end
local Point=Object:extend() function Point:new(x,y) self.x=x or 0 self.y=y or 0 end
local Rect=Point:extend() function Rect:new(x,y,w,h) Rect.super.new(self,x,y) self.w=w or 0 self.h=h or 0 end
function Rect:area() return self.w*self.h end
local s=0 for i=1,200000 do local r=Rect(i,2,3,i%5) s=s+r:area()+r.x if r:is(Point) then s=s+1 end end print(s)
