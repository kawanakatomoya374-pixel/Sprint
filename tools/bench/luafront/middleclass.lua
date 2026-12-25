local function includeMixin(k,m) for n,f in pairs(m) do if n~='included' then k[n]=f end end return k end
local function class(name,super) local dict={} dict.__index=dict local k={name=name,super=super,__instanceDict=dict} if super then setmetatable(dict,{__index=super.__instanceDict}) end
setmetatable(k,{__index=function(_,key) local v=rawget(dict,key) if v==nil and super then return super[key] end return v end,__call=function(self,...) return self:new(...) end,__newindex=function(_,key,f) dict[key]=f end})
rawset(k,'new',function(self,...) local o=setmetatable({class=self},self.__instanceDict) o:initialize(...) return o end) return k end
local Animal=class('Animal') function Animal:initialize(n) self.n=n end function Animal:speak() return 1 end function Animal:getn() return self.n end
local Dog=class('Dog',Animal) function Dog:initialize(n) Animal.initialize(self,n) self.t=2 end function Dog:speak() return self.t end
local s=0 for i=1,150000 do local d=Dog:new(i%7) s=s+d:speak()+d:getn() end print(s)
