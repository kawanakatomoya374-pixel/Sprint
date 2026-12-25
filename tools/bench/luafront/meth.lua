local P={} P.__index=P function P.new(x) return setmetatable({x=x,n=0},P) end function P:add(k) self.x=self.x+k self.n=self.n+1 return self.x end
local o=P.new(1) local s=0 for i=1,2e7 do s=s+o:add(1)%7 end print(s,o.n)
