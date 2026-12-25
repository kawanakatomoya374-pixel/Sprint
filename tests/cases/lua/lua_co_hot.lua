-- coroutines resumed from loops that run compiled
local function gen(n) return coroutine.wrap(function() for i=1,n do coroutine.yield(i,i*2) end return "end" end) end
local s=0 for r=1,200 do local g=gen(20) while true do local a,b=g() if a=="end" then break end s=s+a*b end end print(s)
-- an error in a wrapped function belongs to the caller, and the coroutine is dead then
local bad,dead=0,0
for i=1,300 do
  local f=coroutine.wrap(function(x) local y=coroutine.yield(x+1) error({code=y}) end)
  local v=f(i)
  local ok,e=pcall(f,v) if not ok and e.code==i+1 then bad=bad+1 end
  local ok2,e2=pcall(f) if not ok2 and e2=="cannot resume dead coroutine" then dead=dead+1 end
end print(bad,dead)
local function direct(i) local f=coroutine.wrap(function(x) coroutine.yield(x) error("oops "..x,0) end) local t=0 for k=1,2 do t=t+f(i) end return t end
local m for i=1,300 do local ok,e=pcall(direct,i) m=tostring(ok)..e end print(m)
-- resume: false and the value; dead ones; the running one
local c1,c2=0,0
for i=1,300 do
  local co=coroutine.create(function(a) if a%3==0 then error("three",0) end local b=coroutine.yield(a) return b,coroutine.status(coroutine.running()) end)
  local ok,v=coroutine.resume(co,i) if ok then c1=c1+v local ok2,w,st=coroutine.resume(co,v+1) c1=c1+w if st=="running" then c2=c2+1 end end
  local ok3,m3=coroutine.resume(co) if not ok3 and m3=="cannot resume dead coroutine" then c2=c2+1 end
end print(c1,c2)
-- coroutines in coroutines, changed upvalues, fields and globals seen by the loop at once
total=0 local up,t=0,{n=0}
local inner=coroutine.wrap(function() while true do for i=1,3 do up=up+i coroutine.yield(i) end end end)
local outer=coroutine.wrap(function() while true do local x=inner()+inner() t.n=t.n+x total=total+1 coroutine.yield(x) end end)
local z=0 for i=1,3000 do local u0,n0,g0=up,t.n,total local x=outer() z=z+x+(up-u0)+(t.n-n0)*(total-g0) end print(z,up,t.n,total)
-- deep yields, many values, none, garbage
local function deep(n) if n==0 then coroutine.yield() return 1 end return 1+deep(n-1) end
local co=coroutine.wrap(function() while true do local d=deep(30) coroutine.yield(d,nil,{d},nil) end end)
local cnt=0 for i=1,600 do local n=select("#",co()) cnt=cnt+n end print(cnt)
local list={} for i=1,20 do list[i]=coroutine.create(function(a) local h={} while true do h[#h+1]={a} if #h>50 then h={} end a=coroutine.yield(#h,"s"..a) end end) end
local sum,len=0,0 for f=1,200 do for i=1,#list do local ok,n,str=coroutine.resume(list[i],f*i) sum=sum+n len=len+#str end end print(sum,len)
-- iterating with one, sorting inside one, a yield across a call from C is refused
local q=0 for r=1,50 do for v in coroutine.wrap(function() local a={5,3,9,1} table.sort(a,function(x,y) return x<y end) for i=1,#a do coroutine.yield(a[i]) end end) do q=q*3%1000003+v end end print(q)
