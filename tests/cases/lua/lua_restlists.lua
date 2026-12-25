-- {...} and its loops in functions called from a loop
local function mn(a,...) for _,v in ipairs{...} do if v<a then a=v end end return a end
local function sum(...) local t={...} local s=0 for i=1,#t do s=s+t[i] end return s end
local function head(...) local t={10,20,...} return t[1]+t[3]*#t end
local function cnt(...) local n=0 for i,v in ipairs({...}) do n=n+i end return n end
local a,b,c,d=0,0,0,0
for i=1,3000 do a=a+mn(i%11,i%4,i%9) b=b+sum(i,2,i%3) c=c+head(i%7,i) d=d+cnt(i,i,i,i) end print(a,b,c,d)
-- lengths that vary, none at all, nils, mixed types
local e=0 for i=1,2000 do if i%5==0 then e=e+sum() elseif i%5<3 then e=e+sum(i) else e=e+sum(i,i,1.5) end end print(e)
local f=0 for i=1,2000 do f=f+cnt(i,i%3==0 and i or nil,i) end print(f)
local function kinds(...) local s='' for _,v in ipairs{...} do s=s..type(v):sub(1,1) end return s end
local g for i=1,900 do g=kinds(i,'x',i*0.5,{},true) end print(g)
-- the list lives on: stored, returned, changed
local keep={} local function pack2(...) local t={...} t.n=select('#',...) return t end
for i=1,800 do keep[i%7+1]=pack2(i,i+1) end print(#keep,keep[3][1],keep[3][2],keep[3].n)
local function chg(...) local t={...} t[1]=t[1]*2 t[#t+1]=5 local s=0 for i,v in ipairs(t) do s=s+i*v end return s end
local h=0 for i=1,1500 do h=h+chg(i,i%4) end print(h)
local function outer(...) local t={...} return function() return #t+t[1] end end
local q=0 for i=1,700 do q=q+outer(i,2,3)() end print(q)
local function two(i) return i,i+1 end local r=0 for i=1,1500 do local t={0,two(i)} r=r+t[3]-t[2]+#t for _,v in ipairs{two(i)} do r=r+v end end print(r)
