-- functions in __newindex: called for new keys only, in every tier
local log,last=0,nil
local function proxy(r) return setmetatable({},{__index=function(_,k) return r[k] end,__newindex=function(_,k,v) log=log+1 last=k r[k]=v end}) end
local r={a=1,b=2} local p=proxy(r)
for i=1,2000 do p.a=p.a+p.b end print(r.a,log,last,rawget(p,'a'))
for i=1,300 do p[i]=i*2 end print(#r,log,last,#p)
-- the function stores into the table itself: the next write is an ordinary one
local n=0 local t=setmetatable({},{__newindex=function(t,k,v) n=n+1 rawset(t,k,v) end})
for i=1,1500 do t.x=i t['k'..i%5]=i end print(n,t.x,t.k0,t.k4)
for i=1,900 do t.y=i if i%3==0 then t.y=nil end end print(n,t.y)
-- it changes, goes away and comes back while the loop runs
local mt={} mt.__newindex=function(t,k,v) n=n+1 end local u=setmetatable({},mt)
for i=1,1200 do
  if i==400 then mt.__newindex=function(t,k,v) n=n+100 end end
  if i==600 then mt.__newindex=nil end
  if i==601 then u.z=nil mt.__newindex=function(t,k,v) n=n-1 end end
  if i==900 then setmetatable(u,nil) end
  u.z=i if i>900 then u.z=nil end
end print(n,u.z)
-- a table, then a function behind it; more and fewer parameters; an upvalue that is written
local back={} local mid=setmetatable({},{__newindex=function(t,k,v) back[k]=(back[k] or 0)+v end}) local front=setmetatable({},{__newindex=mid})
for i=1,700 do front.q=i end print(back.q,rawget(mid,'q'),rawget(front,'q'))
local c=0 local few=setmetatable({},{__newindex=function(t,k) c=c+#k end}) local more=setmetatable({},{__newindex=function(t,k,v,w) c=c+v+(w or 1) end}) local any=setmetatable({},{__newindex=function(...) c=c+select('#',...) end})
for i=1,500 do few.abc=i more.x=i any.y=i end print(c)
-- a read-only table; errors carry on out of the function
local ro=setmetatable({},{__index={v=1},__newindex=function(t,k) error('no '..k,2) end}) local bad=0
for i=1,400 do local ok,e=pcall(function() ro.v=i end) if not ok and e:find('no v') then bad=bad+1 end end print(bad,ro.v)
-- results are thrown away, operands stay
local w=setmetatable({},{__newindex=function(t,k,v) return v,k,1 end}) local s=0
for i=1,600 do local a,b=i,i+1 w.g=a s=s+a*2+b w[i]=b s=s-b end print(s,next(w))
-- classes that count their writes, methods on the way
local C={} C.__index=C C.__newindex=function(o,k,v) C.w=C.w+1 rawset(o,k,v) end rawset(C,'w',0)
function C.new(x) local o=setmetatable({},C) o.x=x o.y=0 return o end function C:go() self.x=self.x+1 self.y=self.y+self.x end
local q=0 for i=1,500 do local o=C.new(i) o:go() o:go() q=q+o.y end print(q,C.w)
