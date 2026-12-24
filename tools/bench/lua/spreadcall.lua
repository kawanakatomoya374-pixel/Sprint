local unpack=unpack or table.unpack
local function add3(a,b,c) return a+b+c end
local s,v=0,{1,2,3}
for i=0,999999 do v[1]=i%10 s=s+add3(unpack(v)) end
print(s)
