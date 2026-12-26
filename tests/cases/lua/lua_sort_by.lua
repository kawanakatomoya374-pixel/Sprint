-- table.sort with comparison functions that are read from their code and not called (a < b, a.k < b.k): the same order and the same errors as calling them
local function show(t,f) local o={} for i,v in ipairs(t) do o[#o+1]=f(v) end print(table.concat(o,',')) end
local t={} for i=1,40 do t[i]={k=(i*37)%11, id=i, [1]=(i*13)%7, s='n'..((i*7)%10), f=((i*31)%9)/2} end
local function id(v) return v.id end
table.sort(t,function(a,b) return a.k<b.k end) show(t,id)
table.sort(t,function(a,b) return a.k>b.k end) show(t,id)
table.sort(t,function(a,b) return a[1]<b[1] end) show(t,id)
table.sort(t,function(a,b) return a.s>b.s end) show(t,id)
table.sort(t,function(a,b) return a.f<b.f end) show(t,id)
table.sort(t,function(a,b) return a["id"]<b["id"] end) show(t,id)
local u={5,2.5,9,1,7.5,3} table.sort(u,function(a,b) return a<b end) show(u,tostring)
table.sort(u,function(a,b) return a>b end) show(u,tostring)
-- mixed int and float fields go to the function
local m={{k=2},{k=1.5},{k=3},{k=0}} table.sort(m,function(a,b) return a.k<b.k end) show(m,function(v) return v.k end)
-- a field that comes from __index
local mt={__index={k=5}} local v={{k=9},setmetatable({},mt),{k=1},setmetatable({},mt)} table.sort(v,function(a,b) return a.k<b.k end) show(v,function(x) return x.k end)
-- errors must stay errors
print(pcall(table.sort,{{k=1},{}},function(a,b) return a.k<b.k end)==false)
print(pcall(table.sort,{{k=1},{k='x'}},function(a,b) return a.k<b.k end)==false)
print(pcall(table.sort,{1,'a',2},function(a,b) return a<b end)==false)
print(pcall(table.sort,{{k=1},false},function(a,b) return a.k<b.k end)==false)
-- __lt on the values
local L={__lt=function(a,b) return a.n<b.n end}
local w={} for i=1,8 do w[i]={k=setmetatable({n=(i*5)%8},L)} end
table.sort(w,function(a,b) return a.k<b.k end) show(w,function(x) return x.k.n end)
-- other forms are not touched
local y={3,1,2} table.sort(y,function(a,b) return b<a end) show(y,tostring)
local z={{k=2,j=1},{k=1,j=2}} table.sort(z,function(a,b) return a.k<b.j end) print(#z)
