local St={} St.__index=St function St.new() return setmetatable({n=0},St) end function St:push(v) self.n=self.n+1 self[self.n]=v end function St:pop() local v=self[self.n] self[self.n]=nil self.n=self.n-1 return v end
local s,t=St.new(),0 for r=1,200 do for i=1,2000 do s:push(i) end for i=1,2000 do t=t+s:pop() end end print(t)
