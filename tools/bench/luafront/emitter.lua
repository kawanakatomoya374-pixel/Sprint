local E={} E.__index=E function E.new() return setmetatable({h={}},E) end function E:on(n,f) local l=self.h[n] if not l then l={} self.h[n]=l end l[#l+1]=f end
function E:emit(n,...) local l=self.h[n] if l then for i=1,#l do l[i](...) end end end
local e,s=E.new(),0 for i=1,4 do e:on("hit",function(a,b) s=s+a*i+b end) e:on("move",function(x) s=s+x end) end for i=1,300000 do e:emit("hit",i%10,1) e:emit("move",2) e:emit("none") end print(s)
