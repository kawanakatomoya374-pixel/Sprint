local function make(step) local c=0 return function() c=c+step return c end end
local fs={}
for i=1,8 do fs[i]=make(i) end
local s=0
for r=1,400000 do for i=1,8 do s=s+fs[i]()%7 end end
print(s)
