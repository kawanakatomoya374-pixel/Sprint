local R={} R.__index=function(self,key) return R[key] or (function() local t={} rawset(self,key,t) return t end)() end
function R:register(s,f) self[s][f]=f return f end function R:emit(s,...) for f in pairs(self[s]) do f(...) end end function R:remove(s,...) local f={...} for i=1,select('#',...) do self[s][f[i]]=nil end end
local r=setmetatable({},R) local n=0 for i=1,4 do r:register('hit',function(a,b) n=n+a*i+b end) end for i=1,150000 do r:emit('hit',i%5,1) r:emit('miss',i) end print(n)
