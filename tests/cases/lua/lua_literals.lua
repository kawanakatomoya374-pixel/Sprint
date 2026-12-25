-- literals of 9 to 16 values, a second setmetatable, float comparisons as values, long concatenations
local m={1,0,0,0,1,0,0,0,1} local function mul(a,b) return {a[1]*b[1]+a[2]*b[4]+a[3]*b[7],a[1]*b[2]+a[2]*b[5]+a[3]*b[8],a[1]*b[3]+a[2]*b[6]+a[3]*b[9],a[4]*b[1]+a[5]*b[4]+a[6]*b[7],a[4]*b[2]+a[5]*b[5]+a[6]*b[8],a[4]*b[3]+a[5]*b[6]+a[6]*b[9],a[7]*b[1]+a[8]*b[4]+a[9]*b[7],a[7]*b[2]+a[8]*b[5]+a[9]*b[8],a[7]*b[3]+a[8]*b[6]+a[9]*b[9]} end
for i=1,1000 do m=mul(m,{1,i%3,0,0,1,0,i%2,0,1}) for k=1,9 do m[k]=m[k]%1000 end end print(table.concat(m,' '))
local last for i=1,500 do last={i,i+1,i+2,i+3,i+4,i+5,i+6,i+7,i+8,i+9,i+10,i+11,i+12,i+13,i+14,i+15} if i%100==0 then last[17]=1 end end print(#last,last[16],last[17])
local r={} for i=1,300 do r[i]={a=i,b=2,c=3,d=4,e=5,f=6,g=7,h=8,i=9,j=10} end local s=0 for i=1,300 do for k,v in pairs(r[i]) do s=s+v end end print(s)
local A={} A.__index=A function A.new(x) return setmetatable({x=x},A) end function A:f() return self.x end local B=setmetatable({},{__index=A}) B.__index=B
function B.new(x) local o=A.new(x) o.y=x*2 return setmetatable(o,B) end function B:g() return self:f()+self.y end s=0 for i=1,2000 do s=s+B.new(i):g() end print(s)
local P={__index=A,__metatable='no'} local ok=0 for i=1,300 do local o=setmetatable({x=1},P) if not pcall(setmetatable,o,B) then ok=ok+1 end end print(ok)
local function lt(a,b) return a<b end local function ge(a,b) return a>=b end local n=0 local nan=0/0 for i=1,2000 do local x=i*0.37%5 if lt(x,2.5) then n=n+1 end if ge(x,i%5+0.5) then n=n+10 end if i%100==0 then if lt(nan,x) or ge(nan,x) then n=n+1e6 end end end print(n)
local o={id=1,name='n',hp=2.5,on=true} local L=0 for i=1,1000 do o.id=i local t='<'..o.id..','..o.name..','..o.hp..','..o.id*2 ..','..o.name..','..o.hp..'>'..i..':'..(i%7)..'.' L=L+#t if i==777 then print(t) end end print(L)
print(#(('x'):rep(600)..5 ..('y'):rep(600)), 1 ..'', -3 ..'|'..0.1)
