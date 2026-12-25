local function f(...) local s=0 for i=1,select('#',...) do local v=select(i,...) s=s+(v or 100) end return s end
local function g(...) local s=0 for i=1,select('#',...) do s=s+(select(i,...)) end return s end
local function l(...) return (select(-1,...)) end
local s=0 for i=1,500 do s=s+f(i,nil,3.5)+g(i,2,3,4,i*0.5)+l(1,i) end print(s)
local t={} for i=1,200 do t[i]=i end for i=1,30 do s=s+g(unpack(t)) end print(s) t[100]=0.5 for i=1,30 do s=s+g(unpack(t)) end print(s)
print((pcall(function() for i=1,300 do l() end end)))
local t=setmetatable({}, {__newindex=function(t,k,v) if k==400 then error("x") end rawset(t,k,v*2) end})
print((pcall(function() for i=1,500 do t[i]=i end end))) print(#t,t[1],t[399],t[400])
local st,n,s={},0,0
for r=1,50 do for i=1,20 do n=n+1 st[n]=i end while n>0 do local v=st[n] st[n]=nil n=n-1 s=s+v+(st[n+1]==nil and 1 or 0) if v==7 and s%3==0 then n=n+1 st[n]=2 end end end print(s,n,#st,next(st))
local q,h,tl={},1,0 for i=1,1000 do tl=tl+1 q[tl]=i if i%3~=0 then local v=q[h] q[h]=nil h=h+1 s=s+v end end print(s,h,tl,q[h-1],q[h])
-- library functions of strings in a loop that no trace takes
local text=("a fox and a fox "):rep(20) local cnt=0
for i=1,30 do local p=1 while true do local a,b=text:find("fox",p,true) if not a then break end cnt=cnt+a p=b+1 end end print(cnt)
print(pcall(function() for i=1,100 do local q=text:nope(i) end end)==false)
