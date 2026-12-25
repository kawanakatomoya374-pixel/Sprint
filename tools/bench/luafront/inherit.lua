local A={} A.__index=A function A:v() return self.a end local B=setmetatable({},{__index=A}) B.__index=B function B:w() return self:v()+1 end
local o=setmetatable({a=3},B) local s=0 for i=1,1e7 do s=s+o:w()+o:v() end print(s)
