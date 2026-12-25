local t={} for r=1,30 do for i=1,50 do t[i]=i end for i=50,1,-1 do t[i]=nil end assert(#t==0) end
for k in pairs(t) do print('left',k) end
local s={n=0,items={}} local c=0
for r=1,200 do for i=1,40 do s.n=s.n+1 s.items[s.n]=i end
  for i=1,40 do c=c+s.items[s.n] s.items[s.n]=nil s.n=s.n-1 end c=c+#s.items end print(c,next(s.items))
local u={} for i=1,20 do u[i]=i end for i=20,3,-1 do u[i]=nil end print(#u,u[2],u[3]) for i=3,9 do u[i]=i*2 end local z=0 for k,v in pairs(u) do z=z+k*v end print(z)
-- a hole, a sparse one, negative
local h={} for r=1,60 do h[1]=1 h[2]=2 h[3]=3 h[r+5]=9 h[2]=nil h[r+5]=nil h[3]=nil h[7]=nil end print(h[1],h[2],h[3]) 
local g={} for r=1,300 do for i=10,14 do g[i]=i end for i=14,10,-1 do g[i]=nil end end print(next(g))
-- a class with a list inside; the table that is written to turns into the class's own metatable
local St={} St.__index=St
function St.new() return setmetatable({items={},n=0},St) end
function St:push(v) self.n=self.n+1 self.items[self.n]=v end
function St:pop() local v=self.items[self.n] self.items[self.n]=nil self.n=self.n-1 return v end
function St:peek() return self.items[self.n] end
local acc=0
for r=1,40 do local s=St.new() for i=1,60 do s:push(i) acc=acc+s:peek() end for i=1,59 do acc=acc-s:pop() end acc=acc+s.n end
print(acc)
do local s=St.new() local real=St.push
  for i=1,300 do
    if i==150 then St.push=function(self,v) self.n=self.n+1 self.items[self.n]=v*2 end end
    if i==200 then s.items=St end      -- the list is now the class itself
    s:push(i) acc=acc+s:peek()
  end
  St.push=real print(acc,s.n,St[250],St[149],St[201]) for i=200,300 do St[i]=nil end
end
do -- the table written to is the one that is read under a name
  local t={k=1} local u={} local s=0
  for i=1,400 do local w=i<250 and u or t w[i]=i s=s+t.k if i==300 then t.k=5 end end
  print(s,#u,t[300],t.k)
end
-- calls of functions not known beforehand: fewer, as many and more arguments, natives, callable tables, varargs
local fs={function(a) return a end,function(a,b) return a+(b or 10) end,function() return 1 end,math.floor,setmetatable({},{__call=function(_,x) return x*2 end}),function(...) return select('#',...) end,
 coroutine.wrap(function(x) while true do x=coroutine.yield(x+1) end end),function(a) local x,y,z if a>3 then x=a end return (x or 0)+(y or 0)+(z or 0) end}
local tot=0
for r=1,300 do for i=1,#fs do tot=tot+fs[i](r%7) end end print(tot)
local function apply(f,...) return f(...) end
for r=1,200 do tot=tot+apply(fs[r%8+1],r) end print(tot)
local function deep(f,n) if n==0 then return f(n) end return deep(f,n-1)+1 end
for r=1,50 do tot=tot+deep(fs[1],r) end print(tot)
local bad={function(a) return a end,42} local errs=0
for r=1,200 do local ok=pcall(function() return bad[r%2+1](r) end) if not ok then errs=errs+1 end end print(errs)
-- a trace that uses many variables of the file
local a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12=1,2,3,4,5,6,7,8,9,10,11,12
local function step(i) a1=a1+a2 a3=a3+a4 a5=a5+a6 a7=a7+a8 a9=a9+a10 a11=a11+a12 if i%50==0 then a2=a2+1 a12=a12-1 end end
for i=1,500 do step(i) end print(a1,a2,a3,a5,a7,a9,a11,a12)
for i=1,500 do a1=a1+a2 a3=a3+a4 a5=a5+a6 a7=a7+a8 a9=a9+a10 a11=a11+a12 end print(a1,a3,a5,a7,a9,a11)
-- loops whose first turn finds a variable without a value
local function best(t) local b,bi for i=1,#t do local v=t[i] if b==nil or v<b then b=v bi=i end end return b,bi end
local z=0 for r=1,300 do local t={} for i=1,r%9+1 do t[i]=(i*r)%13 end local b,bi=best(t) z=z+b*100+bi end print(z)
-- methods through metatables that change
local Base={} Base.__index=Base function Base:name() return 'base' end function Base:id() return 1 end
local Der=setmetatable({},{__index=Base}) Der.__index=Der function Der:id() return 2 end
local o=setmetatable({},Der) local cnt={}
for i=1,600 do
  if i==200 then Der.name=function() return 'der' end end
  if i==300 then Der.id=nil end
  if i==400 then o.name=function() return 'own' end end
  if i==450 then o.name=nil Der.name=nil end
  if i==500 then setmetatable(o,Base) end
  if i==550 then Base.id=function() return 7 end end
  local k=o:name()..o:id() cnt[k]=(cnt[k] or 0)+1
end
local ks={} for k,v in pairs(cnt) do ks[#ks+1]=k..'='..v end table.sort(ks) print(table.concat(ks,' '))
-- swaps and copies
local p,q,w=1,2,3 for i=1,501 do p,q=q,p local t=w w=t q=q+w end print(p,q,w)
-- a function that takes one argument and any number more, among others in a loop
local mix={function(a) return a+1 end,function(a,...) return a+select('#',...) end,function(a,...) local t={...} return a-#t end} local mt=0
for i=1,900 do mt=mt+mix[i%3+1](i)+mix[2](i)+mix[3](i,1,2) end print(mt)
-- a list that gets shorter in a loop that also reads further on
local o={} for i=1,40 do o[i]={v=i*2%13} end local m=0
for rep=1,3 do for i=1,40 do if i%7<3 then m=m+2 end o[i],o[i-1]=o[i+1],o[40-i] end end
local x,y=0,0 for k,e in pairs(o) do y=y+1 x=(x+k*7+e.v*3)%1000003 end print(y,x,m)
