-- functions in __index, rawget, middleclass-like classes
local function class(name,super) local dict={} dict.__index=dict local k={name=name,super=super,D=dict}
 if super then setmetatable(dict,{__index=super.D}) end
 setmetatable(k,{__index=function(_,key) local v=rawget(dict,key) if v==nil and super then return super[key] end return v end,
  __call=function(self,...) return self:new(...) end,__newindex=function(_,key,f) dict[key]=f end})
 rawset(k,'new',function(self,...) local o=setmetatable({class=self},self.D) o:init(...) return o end) return k end
local A=class('A') function A:init(n) self.n=n end function A:hi() return 1 end function A:get() return self.n end
local B=class('B',A) function B:init(n) A.init(self,n) self.t=2 end function B:hi() return self.t end
local C=class('C',B) function C:init(n) B.init(self,n*2) end
local s=0 for i=1,3000 do local d=B:new(i%7) local e=C(i%5) s=s+d:hi()+d:get()+e:hi()*e:get() end print(s)
for i=1,3000 do local k=i%3==0 and A or i%3==1 and B or C s=s+k:new(i%4):get() if k.nothing~=nil then s=s+1000 end end print(s)
-- the object handed to the function is the one that has the metatable
local base={x=5} local mid=setmetatable({y=6},{__index=function(t,k) return t==base and 1 or rawget(t,'y') end}) local top=setmetatable({},{__index=mid})
local z=0 for i=1,2000 do z=z+top.q+top.y end print(z)
-- defaults, counters, memoised values
local calls=0 local dflt=setmetatable({},{__index=function(t,k) calls=calls+1 return 7 end}) for i=1,2000 do z=z+dflt.a end print(z,calls)
local memo=setmetatable({},{__index=function(t,k) local v=k*2 t[k]=v return v end}) for r=1,3 do for i=1,1000 do z=z+memo[i] end end print(z)
local many=setmetatable({},{__index=function(t,k) return 1,2,3 end}) for i=1,1000 do local a,b=many.a z=z+a+(b==nil and 1 or 0) end print(z)
local none=setmetatable({},{__index=function(t,k) end}) for i=1,1000 do if none.a==nil then z=z+1 end end print(z)
local one=setmetatable({},{__index=function(t) return t.w end,}) rawset(one,'w',3) for i=1,1000 do z=z+one.a end print(z)
local rest=setmetatable({},{__index=function(...) return select('#',...) end}) for i=1,1000 do z=z+rest.a end print(z)
-- changing while it runs
local mt={__index=function(t,k) return 1 end} local o=setmetatable({},mt) local q=0
for i=1,3000 do if i==1500 then mt.__index=function(t,k) return 10 end elseif i==2500 then mt.__index={k=100} end q=q+o.k end print(q)
local bad=setmetatable({},{__index=function(t,k) if k=='boom' then error('no '..k) end return 1 end})
for i=1,300 do q=q+bad.x end print((select(2,pcall(function() for i=1,300 do q=q+bad.x end return bad.boom end)):gsub(".*: ",""))) print(q)
local co=coroutine.wrap(function() local t=setmetatable({},{__index=function(t,k) coroutine.yield(k) return 3 end}) for i=1,500 do q=q+t.a end return 'end' end)
if jit then local n=0 repeat n=n+1 until co()=='end' print(n,q) end
local rg={a=1,b={2},c='x',d=false} local rs=0 for i=1,2000 do rs=rs+rawget(rg,'a')+rawget(rg,'b')[1]+#rawget(rg,'c')+(rawget(rg,'d')==false and 1 or 0)+(rawget(rg,'e')==nil and 1 or 0) if i%500==0 then rg.a=rg.a+0.5 end end print(rs)
