local function it(t) if t[1]~=nil then return ipairs(t) end return pairs(t) end
local sel={ipairs,pairs} local s=0
for r=1,300 do local t={r,2,3,x=4} for k,v in it(t) do s=s+v end for k,v in sel[r%2+1](t) do s=s+v if v==2 then t[2]=nil end end for k in it({a=1,b=2}) do s=s+#k end end print(s)
local f,t,c=ipairs({5,6,7}) print(f(t,0)) print((f(t,3))) print(f(t,1)) for i,v in f,t,1 do s=s+i*v end print(s) for i,v in f,t,c do s=s+i*v end print(s)
local n=next for k,v in n,{a=1} do s=s+v end for k,v in n,{5,6,7},1 do s=s+v end print(s)
local function nest(t) local o=0 for _,a in it(t) do for _,b in it(a) do for q,d in it(b) do if d==3 then break end o=o+d end end end return o end
local z={} for i=1,20 do z[i]={{1,2,3,4},{a=5},{}} end for i=1,50 do s=s+nest(z) end print(s)
local function cnt(n) local i=0 return function() i=i+1 if i<=n then return i,i*2,i*3 end end end for r=1,100 do for a,b,c in cnt(10) do s=s+a+b+c end end print(s)
local my=function(t) return next,t,nil end for r=1,100 do for k,v,w in my({1,2,z=3}) do s=s+v if w then error() end end end print(s)
local co=coroutine.wrap(function() for k,v in it({1,2,3}) do coroutine.yield(v) end for k,v in sel[2]({q=9}) do coroutine.yield(v) end end) print(co(),co(),co(),co())
local fs={} for k,v in it({1,2,3}) do fs[k]=function() v=v+1 return v end end print(fs[1](),fs[1](),fs[2]())
print(pcall(function() for k,v in it(nil) do end end)==false, pcall(ipairs)==false)
local ct=setmetatable({},{__call=function(self,s,c) c=(c or 0)+1 if c<4 then return c,s end end}) for k,v in ct,7 do s=s+k*v end print(s)
