-- new names written in hot loops
local Q={} Q.__index=Q
local function new() return setmetatable({n=0},Q) end
function Q:push(v) local e={v=v} if self.last then self.last.next=e else self.first=e end self.last=e self.n=self.n+1 end
function Q:pop() local e=self.first self.first=e.next if not self.first then self.last=nil end self.n=self.n-1 return e.v end
local q=new() for i=1,5000 do q:push(i) end local s=0 for i=1,4000 do s=s+q:pop() end print(s,q.n)
local l=nil for i=1,3000 do local e={v=i} e.next=l l=e end local c=0 while l do c=c+l.v l=l.next end print(c)
local o={} for i=1,3000 do o[i]={x=i} end for i=1,3000 do o[i].y=i*2 end for i=1,3000 do o[i].z=o[i].y..'' end s=0 for i=1,3000 do s=s+o[i].x+o[i].y+#o[i].z end print(s)
for i=1,3000 do local t=o[(i-1)%1500+1] if t.w==nil then t.w=i end s=s+t.w end print(s)
for i=1,3000 do local t,u=o[i],o[(i%10==0) and i or i%3000+1] t.k=(t.k or 0)+1 s=s+(u.k or 50) end print(s)
for i=1,3000 do local t=o[i] t.a=i t.b=i+1 t.c=t.a+t.b s=s+t.c end print(s)
local P=setmetatable({},{__newindex=function(t,k,v) rawset(t,k,v*2) end}) local ob={} for i=1,2000 do ob[i]=setmetatable({},i<1500 and {} or getmetatable(P)) end for i=1,2000 do ob[i].v=i end for i=1,2000 do s=s+ob[i].v end print(s)
local d={} for i=1,2000 do d[i]={} end for r=1,3 do for i=1,2000 do local t=d[i] if r==1 then t.p=i elseif r==2 then t.q=t.p else t.p=nil end end end for i=1,2000 do s=s+(d[i].p or 1)+d[i].q end print(s)
local same={} for i=1,3000 do local a,b=o[i],o[i] a.m=i b.m=b.m+1 s=s+a.m end print(s)
local root local function ins(k) if not root then root={k=k} return end local n=root while true do if k<n.k then if n.l then n=n.l else n.l={k=k} return end elseif k>n.k then if n.r then n=n.r else n.r={k=k} return end else return end end end
local r=7 for i=1,4000 do r=(r*1103+12345)%65536 ins(r) end local function dep(n) if not n then return 0,0 end local a,c1=dep(n.l) local b,c2=dep(n.r) return math.max(a,b)+1,c1+c2+1 end print(dep(root))
local cnt={} for i=1,3000 do local k='k'..i%50 cnt[k]=(cnt[k] or 0)+1 end local z=0 for k,v in pairs(cnt) do z=z+v end print(z)
